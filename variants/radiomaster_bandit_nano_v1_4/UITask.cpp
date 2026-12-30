#include "UITask.h"

#include <cstdio>
#include <cstring>

#if defined(ENABLE_WIFI_INTERFACE)
#include <WiFi.h>
#endif

#include "target.h"

static constexpr uint32_t UI_REFRESH_INTERVAL_MS = 1000U;
static constexpr uint32_t UI_MIN_REDRAW_MS = 200U;

static void buildTransportLabel(char* out, size_t outLen) {
#if defined(ENABLE_USB_INTERFACE) && defined(BLE_PIN_CODE) && defined(ENABLE_WIFI_INTERFACE)
  snprintf(out, outLen, "USB+BLE+WiFi");
#elif defined(ENABLE_USB_INTERFACE) && defined(BLE_PIN_CODE)
  snprintf(out, outLen, "USB+BLE");
#elif defined(ENABLE_USB_INTERFACE)
  snprintf(out, outLen, "USB Serial");
#elif defined(BLE_PIN_CODE)
  snprintf(out, outLen, "BLE");
#else
  snprintf(out, outLen, "Serial CLI");
#endif
}

static void populateWifiIp(char* out, size_t outLen) {
#if defined(ENABLE_WIFI_INTERFACE)
  if (WiFi.status() == WL_CONNECTED) {
    IPAddress ip = WiFi.localIP();
    snprintf(out, outLen, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
  } else {
    snprintf(out, outLen, "DISCONNECTED");
  }
#else
  snprintf(out, outLen, "DISABLED");
#endif
}

#ifdef BANDIT_ROLE_COMPANION

UITask::UITask(BanditNanoBoard* b, BanditDisplay* d)
    : AbstractUITask(b, nullptr),
      _banditBoard(b),
      _banditDisplay(d),
      _nodePrefs(nullptr),
      _mesh(nullptr),
      _blePin(0),
      _model(b->hal(), b->powerController(), b->arbiter()),
      _lastRenderMs(0),
      _lastJoyAdc(JOY_ADC_IDLE) {}

void UITask::begin(DisplayDriver* disp, SensorManager* sens, NodePrefs* node_prefs,
                   MultiSerialInterface* serial, BaseChatMesh* mesh, uint32_t ble_pin,
                   const char* ver, const char* build_date) {
  (void)disp;
  (void)sens;
  (void)ver;
  (void)build_date;
  _interfaceManager = serial;
  _nodePrefs = node_prefs;
  _mesh = mesh;
  _blePin = ble_pin;
  _model.reset();
  _model.setRole(BanditRole::COMPANION);
  refreshSnapshot();
  if (_banditDisplay != nullptr && _banditDisplay->isHardwareOk()) {
    _model.render(*_banditDisplay, _lastJoyAdc);
    _banditDisplay->endFrame();
  }
  _lastRenderMs = millis();
}

void UITask::notify(UIEventType t) {
  (void)t;
}

void UITask::onMessageRecv(mesh::Packet* pkt, const ContactInfo& from, uint8_t txt_type,
                           uint32_t sender_timestamp, const char* text) {
  (void)pkt;
  (void)txt_type;
  (void)sender_timestamp;
  _model.pushMessage(from.name[0] ? from.name : "Peer", text, millis());
}

void UITask::onChannelMessageRecv(mesh::Packet* pkt, ChannelDetails& channel_details,
                                  const char* text) {
  (void)pkt;
  _model.pushMessage(channel_details.name[0] ? channel_details.name : "Chan", text, millis());
}

void UITask::onQueueSizeChanged(int msgcount) {
  (void)msgcount;
}

void UITask::onDiscoveredContact(ContactInfo& contact, bool is_new, uint8_t path_len,
                                 const uint8_t* path) {
  (void)contact;
  (void)is_new;
  (void)path_len;
  (void)path;
}

void UITask::refreshSnapshot() {
  BanditUiSnapshot snap;
  memset(&snap, 0, sizeof(snap));
  snap.role = BanditRole::COMPANION;
  if (_nodePrefs != nullptr && _nodePrefs->node_name[0] != '\0') {
    strncpy(snap.callsign, _nodePrefs->node_name, sizeof(snap.callsign) - 1);
    snap.freqMhz = _nodePrefs->freq;
    snap.bwKhz = _nodePrefs->bw;
    snap.sf = _nodePrefs->sf;
    snap.cr = _nodePrefs->cr;
  } else {
    strncpy(snap.callsign, "BanditNano", sizeof(snap.callsign) - 1);
    snap.freqMhz = LORA_FREQ;
    snap.bwKhz = LORA_BW;
    snap.sf = LORA_SF;
    snap.cr = LORA_CR;
  }
  snap.lastRssi = static_cast<int16_t>(radio_driver.getLastRSSI());
  snap.lastSnr = radio_driver.getLastSNR();
  snap.noiseFloor = static_cast<int16_t>(radio_driver.getNoiseFloor());
  snap.uptimeSec = millis() / 1000U;
  buildTransportLabel(snap.transport, sizeof(snap.transport));
  snap.clientConnected = (_interfaceManager != nullptr) && _interfaceManager->isConnected();
  snap.blePin = _blePin;
  populateWifiIp(snap.wifiIp, sizeof(snap.wifiIp));
  snap.contactCount = (_mesh != nullptr && _mesh->getNumContacts() > 0)
                          ? static_cast<uint16_t>(_mesh->getNumContacts())
                          : 0;
  snap.radioOk = (_banditBoard->hal().readRadioVersionRegister() == SX1276_EXPECTED_VERSION);
  snap.oledOk = (_banditDisplay != nullptr) && _banditDisplay->isHardwareOk();
  _model.updateSnapshot(snap);
}

void UITask::loop() {
  uint32_t now = millis();
  _lastJoyAdc = _banditBoard->hal().readJoystickAdcRaw();
  JoyEvent ev = _banditBoard->joystick().poll(_lastJoyAdc, now);
  if (ev != JoyEvent::NONE) {
    _model.handleEvent(ev);
    if (_model.consumeAdvertRequest() && _mesh != nullptr && _nodePrefs != nullptr) {
      mesh::Packet* pkt = (_nodePrefs->advert_loc_policy == ADVERT_LOC_NONE)
                              ? _mesh->createSelfAdvert(_nodePrefs->node_name)
                              : _mesh->createSelfAdvert(_nodePrefs->node_name,
                                                        sensors.node_lat, sensors.node_lon);
      if (pkt != nullptr) {
        _mesh->sendZeroHop(pkt);
      }
    }
  }

  bool needRefresh = (now - _lastRenderMs >= UI_REFRESH_INTERVAL_MS);
  bool needDirty = _model.isDirty() && (now - _lastRenderMs >= UI_MIN_REDRAW_MS);
  if (_banditDisplay != nullptr && (needRefresh || needDirty)) {
    refreshSnapshot();
    _model.render(*_banditDisplay, _lastJoyAdc);
    _banditDisplay->endFrame();
    _model.clearDirty();
    _lastRenderMs = now;
  }
}

#else  // BANDIT_ROLE_REPEATER or BANDIT_ROLE_ROOM_SERVER

UITask::UITask(BanditNanoBoard* b, BanditDisplay* d)
    : _banditBoard(b),
      _banditDisplay(d),
      _nodePrefs(nullptr),
#ifdef BANDIT_ROLE_ROOM_SERVER
      _role(BanditRole::ROOM_SERVER),
#else
      _role(BanditRole::REPEATER),
#endif
      _model(b->hal(), b->powerController(), b->arbiter()),
      _lastRenderMs(0),
      _lastJoyAdc(JOY_ADC_IDLE) {}

static void onRxActivityThunk(int len, float rssi, float snr, void* ctx) {
  UITask* self = static_cast<UITask*>(ctx);
  if (self == nullptr) return;
  char buf[40];
  snprintf(buf, sizeof(buf), "RX %dB RS:%d SN:%+.1f",
           len, static_cast<int>(rssi), static_cast<double>(snr));
  self->pushActivityMessage("LoRa", buf);
}

void UITask::begin(NodePrefs* node_prefs, const char* build_date,
                   const char* firmware_version, const char* role_lbl) {
  (void)build_date;
  (void)firmware_version;
  (void)role_lbl;
  _nodePrefs = node_prefs;
  _model.reset();
  _model.setRole(_role);
  radio_driver.attachRxActivityCallback(&onRxActivityThunk, this);
  refreshSnapshot();
  if (_banditDisplay != nullptr && _banditDisplay->isHardwareOk()) {
    _model.render(*_banditDisplay, _lastJoyAdc);
    _banditDisplay->endFrame();
  }
  _lastRenderMs = millis();
}

void UITask::pushActivityMessage(const char* sender, const char* text) {
  _model.pushMessage(sender, text, millis());
}

void UITask::refreshSnapshot() {
  BanditUiSnapshot snap;
  memset(&snap, 0, sizeof(snap));
  snap.role = _role;
  if (_nodePrefs != nullptr && _nodePrefs->node_name[0] != '\0') {
    strncpy(snap.callsign, _nodePrefs->node_name, sizeof(snap.callsign) - 1);
    snap.freqMhz = _nodePrefs->freq;
    snap.bwKhz = _nodePrefs->bw;
    snap.sf = _nodePrefs->sf;
    snap.cr = _nodePrefs->cr;
  } else {
    strncpy(snap.callsign,
            _role == BanditRole::ROOM_SERVER ? "Bandit-Room" : "Bandit-RPT",
            sizeof(snap.callsign) - 1);
    snap.freqMhz = LORA_FREQ;
    snap.bwKhz = LORA_BW;
    snap.sf = LORA_SF;
    snap.cr = LORA_CR;
  }
  snap.lastRssi = static_cast<int16_t>(radio_driver.getLastRSSI());
  snap.lastSnr = radio_driver.getLastSNR();
  snap.noiseFloor = static_cast<int16_t>(radio_driver.getNoiseFloor());
  snap.uptimeSec = millis() / 1000U;
  buildTransportLabel(snap.transport, sizeof(snap.transport));
  snap.clientConnected = false;
  snap.blePin = 0;
  populateWifiIp(snap.wifiIp, sizeof(snap.wifiIp));
  snap.contactCount = 0;
  snap.radioOk = (_banditBoard->hal().readRadioVersionRegister() == SX1276_EXPECTED_VERSION);
  snap.oledOk = (_banditDisplay != nullptr) && _banditDisplay->isHardwareOk();
  _model.updateSnapshot(snap);
}

void UITask::loop() {
  uint32_t now = millis();
  _lastJoyAdc = _banditBoard->hal().readJoystickAdcRaw();
  JoyEvent ev = _banditBoard->joystick().poll(_lastJoyAdc, now);
  if (ev != JoyEvent::NONE) {
    _model.handleEvent(ev);
    (void)_model.consumeAdvertRequest();
  }

  bool needRefresh = (now - _lastRenderMs >= UI_REFRESH_INTERVAL_MS);
  bool needDirty = _model.isDirty() && (now - _lastRenderMs >= UI_MIN_REDRAW_MS);
  if (_banditDisplay != nullptr && (needRefresh || needDirty)) {
    refreshSnapshot();
    _model.render(*_banditDisplay, _lastJoyAdc);
    _banditDisplay->endFrame();
    _model.clearDirty();
    _lastRenderMs = now;
  }
}

#endif
