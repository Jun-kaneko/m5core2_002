#include "BleLink.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <freertos/stream_buffer.h>

// NimBLEの内部関数。通知の購読設定(CCCD)に必要な権限を決める。
extern "C" void ble_gatts_set_clt_cfg_perm_flags(uint8_t flags);

namespace {

constexpr char kService[] = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
constexpr char kRx[] = "6e400002-b5a3-f393-e0a9-e50e24dcca9e";
constexpr char kTx[] = "6e400003-b5a3-f393-e0a9-e50e24dcca9e";
constexpr size_t kRxBytes = 16 * 1024;

StreamBufferHandle_t rxStream = nullptr;
NimBLEServer* server = nullptr;
NimBLECharacteristic* tx = nullptr;
volatile bool isConnected = false;
volatile bool isSecure = false;
volatile uint32_t currentPasskey = 0;
volatile uint16_t connHandle = BLE_HS_CONN_HANDLE_NONE;
volatile unsigned lost = 0;

class ServerCallbacks : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*, NimBLEConnInfo& info) override {
    connHandle = info.getConnHandle();
    isConnected = true;
    Serial.printf("[%lu] ble connected\n", millis());
    // 会話の一部が流れるので、つながったらすぐに暗号化を求める。
    NimBLEDevice::startSecurity(info.getConnHandle());
  }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int reason) override {
    isConnected = false;
    isSecure = false;
    currentPasskey = 0;
    connHandle = BLE_HS_CONN_HANDLE_NONE;
    Serial.printf("[%lu] ble disconnected reason=0x%x\n", millis(), reason);
  }
  void onMTUChange(uint16_t mtu, NimBLEConnInfo&) override {
    Serial.printf("[%lu] ble mtu=%u\n", millis(), mtu);
  }
  uint32_t onPassKeyDisplay() override {
    // 毎回違う番号にする。番号はログに出さず、画面にだけ表示する。
    uint32_t key = 100000 + esp_random() % 900000;
    currentPasskey = key;
    Serial.printf("[%lu] ble passkey shown on screen\n", millis());
    return key;
  }
  void onAuthenticationComplete(NimBLEConnInfo& info) override {
    currentPasskey = 0;
    isSecure = info.isEncrypted() && info.isAuthenticated();
    Serial.printf("[%lu] ble auth encrypted=%d authenticated=%d bonded=%d\n", millis(),
                  info.isEncrypted(), info.isAuthenticated(), info.isBonded());
    if (!isSecure) server->disconnect(info.getConnHandle());
  }
};

class RxCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo&) override {
    NimBLEAttValue v = c->getValue();
    size_t sent = xStreamBufferSend(rxStream, v.data(), v.size(), 0);
    lost += v.size() - sent;
  }
};

ServerCallbacks serverCallbacks;
RxCallbacks rxCallbacks;

}  // namespace

namespace ble {

void begin(const char* name) {
  rxStream = xStreamBufferCreate(kRxBytes, 1);
  NimBLEDevice::init(name);
  NimBLEDevice::setMTU(517);
  NimBLEDevice::setSecurityAuth(true, true, true);  // ペアリング保存、番号の確認、LE Secure Connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);

  server = NimBLEDevice::createServer();
  server->setCallbacks(&serverCallbacks, false);
  server->advertiseOnDisconnect(true);

  NimBLEService* service = server->createService(kService);
  tx = service->createCharacteristic(
      kTx, NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC |
               NIMBLE_PROPERTY::READ_AUTHEN);
  NimBLECharacteristic* rx = service->createCharacteristic(
      kRx, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC |
               NIMBLE_PROPERTY::WRITE_AUTHEN);
  rx->setCallbacks(&rxCallbacks);

  // 購読にも暗号化を求める。標準では暗号化なしで購読でき、アプリが暗号化の
  // 完了前に送信を始めて、最初のデータが拒否される。
  ble_gatts_set_clt_cfg_perm_flags(BLE_ATT_F_READ | BLE_ATT_F_READ_ENC | BLE_ATT_F_WRITE |
                                   BLE_ATT_F_WRITE_ENC | BLE_ATT_F_WRITE_AUTHEN);
  server->start();

  // 128ビットのUUIDと名前は1つのパケットに入りきらないので、名前は応答側に載せる。
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->enableScanResponse(true);
  adv->addServiceUUID(kService);
  adv->setName(name);
  // 単位は0.625ms。PCのスキャンが途切れがちでも拾われるよう、20〜30ms間隔で発信する。
  adv->setMinInterval(32);
  adv->setMaxInterval(48);
  bool ok = adv->start();
  Serial.printf("[%lu] ble advertising=%d name=%s bonds=%d\n", millis(), ok, name,
                NimBLEDevice::getNumBonds());
}

bool connected() { return isConnected; }
bool secure() { return isSecure; }
uint32_t passkey() { return currentPasskey; }
unsigned overflowBytes() { return lost; }

int read() {
  uint8_t b;
  return xStreamBufferReceive(rxStream, &b, 1, 0) == 1 ? b : -1;
}

void send(const std::string& line) {
  if (!isSecure) return;
  const std::string data = line + "\n";
  const uint16_t mtu = server->getPeerMTU(connHandle);
  const size_t chunk = mtu > 23 ? mtu - 3 : 20;
  for (size_t i = 0; i < data.size(); i += chunk) {
    const size_t n = std::min(chunk, data.size() - i);
    if (!tx->notify(reinterpret_cast<const uint8_t*>(data.data()) + i, n)) {
      Serial.printf("[%lu] ble notify failed\n", millis());
      return;
    }
  }
}

void forgetAll() {
  NimBLEDevice::deleteAllBonds();
  if (isConnected) server->disconnect(connHandle);
}

}  // namespace ble
