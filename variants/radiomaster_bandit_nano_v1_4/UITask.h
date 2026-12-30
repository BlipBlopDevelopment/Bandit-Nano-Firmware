#pragma once

#include <Arduino.h>
#include <helpers/ui/DisplayDriver.h>
#include <helpers/SensorManager.h>

#include "BanditDisplay.h"
#include "BanditNanoBoard.h"
#include "BanditUiModel.h"

#ifdef BANDIT_ROLE_COMPANION
#include <helpers/BaseChatMesh.h>
#include <helpers/CompanionNodePrefs.h>
#include <helpers/MultiSerialInterface.h>
#include <helpers/ui/AbstractUITask.h>

class UITask : public AbstractUITask {
public:
  UITask(BanditNanoBoard* board, BanditDisplay* display);

  void begin(DisplayDriver* display, SensorManager* sensors, NodePrefs* node_prefs,
             MultiSerialInterface* serial, BaseChatMesh* mesh, uint32_t ble_pin,
             const char* ver, const char* build_date);

  void notify(UIEventType t = UIEventType::none) override;
  void onMessageRecv(mesh::Packet* pkt, const ContactInfo& from, uint8_t txt_type,
                     uint32_t sender_timestamp, const char* text) override;
  void onChannelMessageRecv(mesh::Packet* pkt, ChannelDetails& channel_details,
                            const char* text) override;
  void onQueueSizeChanged(int msgcount) override;
  void onDiscoveredContact(ContactInfo& contact, bool is_new, uint8_t path_len,
                           const uint8_t* path) override;
  void loop() override;

private:
  BanditNanoBoard* _banditBoard;
  BanditDisplay* _banditDisplay;
  NodePrefs* _nodePrefs;
  BaseChatMesh* _mesh;
  uint32_t _blePin;
  BanditUiModel _model;
  uint32_t _lastRenderMs;
  int _lastJoyAdc;

  void refreshSnapshot();
};

#else  // BANDIT_ROLE_REPEATER or BANDIT_ROLE_ROOM_SERVER

#include <helpers/CommonCLI.h>

class UITask {
public:
  UITask(BanditNanoBoard* board, BanditDisplay* display);

  void begin(NodePrefs* node_prefs, const char* build_date,
             const char* firmware_version, const char* role_lbl);
  void loop();
  void pushActivityMessage(const char* sender, const char* text);

private:
  BanditNanoBoard* _banditBoard;
  BanditDisplay* _banditDisplay;
  NodePrefs* _nodePrefs;
  BanditRole _role;
  BanditUiModel _model;
  uint32_t _lastRenderMs;
  int _lastJoyAdc;

  void refreshSnapshot();
};

#endif
