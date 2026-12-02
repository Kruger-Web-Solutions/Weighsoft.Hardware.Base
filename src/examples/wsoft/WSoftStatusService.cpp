#include <Features.h>
#if FT_ENABLED(FT_WSOFT)

#include <examples/wsoft/WSoftStatusService.h>

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include <RestartService.h>

#include <approval.h>
#include <hilo.h>
#include <hub_web.h>
#include <loadcell.h>
#include <scale.h>
#include <weighings.h>
#include <wsoft_djb.h>
#include <wsoft_screen.h>
#include <wsoft_ui.h>
#include <wsoft_ui_model.h>

namespace {

// Maps the pure view onto an ArduinoJson object.
class JsonObjectSink : public WSoftJsonSink {
 public:
  explicit JsonObjectSink(JsonObject& root) : _root(root) {}
  void put_null(const char* key) override {
    // ArduinoJson 6 stores a null string pointer as JSON null.
    _root[key] = (const char*)nullptr;
  }
  void put_bool(const char* key, bool value) override { _root[key] = value; }
  void put_int(const char* key, int64_t value) override {
    if (value >= LONG_MIN && value <= LONG_MAX) {
      _root[key] = (long)value;
    } else {
      _root[key] = (double)value;  // whole grams beyond 32 bits are still exact in a double
    }
  }
  void put_str(const char* key, const char* value) override {
    // ArduinoJson 6 keeps a const char* by pointer but copies a char*. Some values are
    // stack buffers or live in the state, which can change before the JSON is sent,
    // so force the copy.
    _root[key] = const_cast<char*>(value);
  }

 private:
  JsonObject& _root;
};

// Same view, ignoring the poll counter and timestamp that change on every pass.
bool sameView(const WSoftSnapshot& a, const WSoftSnapshot& b) {
  return a.valid == b.valid && a.display_ready == b.display_ready && a.linked == b.linked && a.fresh == b.fresh &&
         a.alarm == b.alarm && a.value == b.value && a.decimals == b.decimals && a.unit == b.unit &&
         a.approval_on == b.approval_on && a.stable == b.stable && a.trade_check == b.trade_check &&
         a.audit_counter == b.audit_counter && a.last_trade_seq == b.last_trade_seq &&
         a.trade_queue == b.trade_queue && a.hub_online == b.hub_online && a.save_waiting == b.save_waiting &&
         a.alarm_test == b.alarm_test && a.lift_off == b.lift_off &&
         strncmp(a.hub_text, b.hub_text, sizeof a.hub_text) == 0;
}

}  // namespace

void WSoftStatus::read(WSoftStatus& status, JsonObject& root) {
  JsonObjectSink sink(root);
  wsoft_view_write(status.snapshot, sink);
}

WSoftStatusService::WSoftStatusService(AsyncWebServer* server,
                                       SecurityManager* securityManager,
                                       AsyncMqttClient* mqttClient,
                                       WSoftSettingsService* settingsService) :
    _httpEndpoint(WSoftStatus::read,
                  this,
                  server,
                  WSOFT_STATUS_ENDPOINT_PATH,
                  securityManager,
                  AuthenticationPredicates::IS_AUTHENTICATED),
    _webSocket(WSoftStatus::read,
               this,
               server,
               WSOFT_STATUS_SOCKET_PATH,
               securityManager,
               AuthenticationPredicates::IS_AUTHENTICATED),
#if FT_ENABLED(FT_MQTT)
    // Retained, so a subscriber that joins later still sees the current state.
    _mqttPub(WSoftStatus::read, this, mqttClient, "", true),
    _mqttClient(mqttClient),
#endif
    _settingsService(settingsService),
    _feedSocket(WSOFT_FEED_SOCKET_PATH) {
  // The weight feed for a Writer board: open and read-only, like /ws/serial.
  server->addHandler(&_feedSocket);
  // A Writer's SAVE tap arrives here as {"cmd":"save"} and is saved like a tap on this board,
  // with all of this board's checks (Rhyno, 14 Nov 2026: the Writer saves through the weigh
  // board, so each load is counted once). Nothing else is accepted on this socket.
  _feedSocket.onEvent([this](AsyncWebSocket*, AsyncWebSocketClient*, AwsEventType type, void* arg, uint8_t* data,
                         size_t len) {
    if (type != WS_EVT_DATA || _settingsService->writerMode()) return;
    AwsFrameInfo* info = static_cast<AwsFrameInfo*>(arg);
    if (!info->final || info->index != 0 || info->len != len || info->opcode != WS_TEXT) return;
    StaticJsonDocument<64> doc;
    if (deserializeJson(doc, data, len) != DeserializationError::Ok) return;
    if (strcmp(doc["cmd"] | "", "save") == 0) weighings_request_save();
  });
  server->on(WSOFT_FEED_ENDPOINT_PATH, HTTP_GET, [](AsyncWebServerRequest* request) {
    request->send(200, "application/json", feedJson());
  });
  AsyncCallbackJsonWebHandler* djbHandler = new AsyncCallbackJsonWebHandler(
      WSOFT_DJB_ENDPOINT_PATH,
      securityManager->wrapCallback(std::bind(&WSoftStatusService::handleDjb, this, std::placeholders::_1, std::placeholders::_2),
                                    AuthenticationPredicates::IS_ADMIN),
      256);
  djbHandler->setMethod(HTTP_POST);
  server->addHandler(djbHandler);
  _securityManager = securityManager;
  server->on(WSOFT_LOADCELL_ENDPOINT_PATH,
             HTTP_GET,
             securityManager->wrapRequest(std::bind(&WSoftStatusService::readLoadcell, this, std::placeholders::_1),
                                          AuthenticationPredicates::IS_ADMIN));
  AsyncCallbackJsonWebHandler* loadcellHandler = new AsyncCallbackJsonWebHandler(
      WSOFT_LOADCELL_ENDPOINT_PATH,
      securityManager->wrapCallback(std::bind(&WSoftStatusService::updateLoadcell, this, std::placeholders::_1, std::placeholders::_2),
                                    AuthenticationPredicates::IS_ADMIN),
      256);
  loadcellHandler->setMethod(HTTP_POST);
  server->addHandler(loadcellHandler);
  server->on(WSOFT_HUB_ENDPOINT_PATH,
             HTTP_GET,
             securityManager->wrapRequest(std::bind(&WSoftStatusService::readHub, this, std::placeholders::_1),
                                          AuthenticationPredicates::IS_ADMIN));
  AsyncCallbackJsonWebHandler* hubHandler = new AsyncCallbackJsonWebHandler(
      WSOFT_HUB_ENDPOINT_PATH,
      securityManager->wrapCallback(std::bind(&WSoftStatusService::updateHub, this, std::placeholders::_1, std::placeholders::_2),
                                    AuthenticationPredicates::IS_ADMIN),
      1024);
  hubHandler->setMethod(HTTP_POST);
  server->addHandler(hubHandler);
  server->on(WSOFT_SAVE_ENDPOINT_PATH,
             HTTP_GET,
             securityManager->wrapRequest(std::bind(&WSoftStatusService::readSave, this, std::placeholders::_1),
                                          AuthenticationPredicates::IS_AUTHENTICATED));
  server->on(WSOFT_SAVE_ENDPOINT_PATH,
             HTTP_POST,
             securityManager->wrapRequest(std::bind(&WSoftStatusService::save, this, std::placeholders::_1),
                                          AuthenticationPredicates::IS_AUTHENTICATED));
  server->on(WSOFT_SCREEN_ENDPOINT_PATH,
             HTTP_GET,
             securityManager->wrapRequest(std::bind(&WSoftStatusService::readScreen, this, std::placeholders::_1),
                                          AuthenticationPredicates::IS_AUTHENTICATED));
  AsyncCallbackJsonWebHandler* screenHandler = new AsyncCallbackJsonWebHandler(
      WSOFT_SCREEN_ENDPOINT_PATH,
      securityManager->wrapCallback(std::bind(&WSoftStatusService::tapScreen, this, std::placeholders::_1, std::placeholders::_2),
                                    AuthenticationPredicates::IS_AUTHENTICATED),
      64);
  screenHandler->setMethod(HTTP_POST);
  server->addHandler(screenHandler);
#if FT_ENABLED(FT_MQTT)
  _mqttClient->onConnect(std::bind(&WSoftStatusService::configureMqtt, this));
  // Topic or MQTT on/off changed on the settings page.
  _settingsService->addUpdateHandler([this](const String&) { configureMqtt(); }, false);
#else
  (void)mqttClient;
#endif
}

namespace {

// Hub link as JSON. Only the address and ids: the pairing key itself never leaves the board.
void sendHub(AsyncWebServerRequest* request, int code, bool restarting, const char* error) {
  static HubWebInfo info;  // holds the backup address list (over 600 bytes): off the web task's stack
  hub_web_info(&info);
  AsyncJsonResponse* response = new AsyncJsonResponse(false, 1024);
  JsonObject root = response->getRoot().to<JsonObject>();
  root["ok"] = error == nullptr;
  if (error != nullptr) root["error"] = error;
  root["paired"] = info.paired;
  root["state"] = hub_state_text(info.state);
  root["online"] = info.state == HUB_ONLINE;
  root["hub_url"] = const_cast<char*>(info.hub_url);
  // Backup addresses of the same Hub (from the pairing code), and the one in use now.
  JsonArray urls = root.createNestedArray("hub_urls");
  for (uint8_t i = 0; i < info.url_count; i++) urls.add(const_cast<char*>(info.hub_urls[i]));
  root["hub_url_in_use"] = info.url_count > 0 ? const_cast<char*>(info.hub_urls[info.active]) : const_cast<char*>(info.hub_url);
  root["key_id"] = const_cast<char*>(info.key_id);
  root["device_id"] = const_cast<char*>(info.device_id);
  root["last_status"] = info.last_status;
  root["last_age_s"] = info.last_age_s;
  root["clock_from_hub"] = info.clock_from_hub;
  root["restarting"] = restarting;
  response->setCode(code);
  response->setLength();
  request->send(response);
}

}  // namespace

namespace {

void putWeighing(JsonObject& root, const char* key, const TradeWeight& w) {
  if (!w.valid) {
    root[key] = (const char*)nullptr;
    return;
  }
  JsonObject out = root.createNestedObject(key);
  char weight[16];
  format_weight(w.value, w.decimals, weight, sizeof weight);
  out["seq"] = w.seq;
  out["weight"] = weight;  // ArduinoJson copies a char*
  out["unit"] = weight_unit_text(w.unit);
  out["at"] = (long)w.at;  // unix seconds
}

void sendSave(AsyncWebServerRequest* request, int code, WsoftSaveResult result, const TradeWeight* saved) {
  WeighingsInfo info;
  weighings_info(&info);
  AsyncJsonResponse* response = new AsyncJsonResponse(false, 512);
  JsonObject root = response->getRoot().to<JsonObject>();
  root["pending"] = (unsigned)info.pending;
  putWeighing(root, "last", info.last);
  if (saved != nullptr) {
    root["ok"] = result == WSOFT_SAVE_SAVED;
    root["result"] = wsoft_save_result_text(result);
    if (result == WSOFT_SAVE_SAVED) putWeighing(root, "saved", *saved);
  }
  response->setCode(code);
  response->setLength();
  request->send(response);
}

}  // namespace

void WSoftStatusService::readSave(AsyncWebServerRequest* request) {
  sendSave(request, 200, WSOFT_SAVE_NONE, nullptr);
}

// Asks the screen task to save the load on the scale and waits for its answer (one pass,
// at most 250 ms; 1.5 s cap). 200 when saved; 409 with the reason when not.
void WSoftStatusService::save(AsyncWebServerRequest* request) {
  TradeWeight saved;
  WsoftSaveResult result = weighings_save(1500, &saved);
  sendSave(request, result == WSOFT_SAVE_SAVED ? 200 : 409, result, &saved);
}

// The words on the board's screen now, for the copy of the screen in the browser.
void WSoftStatusService::readScreen(AsyncWebServerRequest* request) {
  AsyncResponseStream* response = request->beginResponseStream("application/json");
  char* words = (char*)malloc(WSOFT_UI_JSON_MAX);
  if (words == nullptr || !ui_model_json(words, WSOFT_UI_JSON_MAX)) {
    free(words);
    delete response;
    request->send(503, "application/json", "{\"error\":\"NOT_READY\"}");
    return;
  }
  response->addHeader("Cache-Control", "no-store");
  response->print(words);
  free(words);
  request->send(response);
}

// A tap on the browser copy, in the screen's own 320 x 240 layout. The screen loop runs it
// like a finger on the panel, so the browser can do what the screen can and nothing more.
void WSoftStatusService::tapScreen(AsyncWebServerRequest* request, JsonVariant& json) {
  int x = json["x"] | -1;
  int y = json["y"] | -1;
  if (!json.is<JsonObject>() || !ui_remote_tap(x, y)) {
    request->send(400, "application/json", "{\"error\":\"BAD_TAP\"}");
    return;
  }
  request->send(200, "application/json", "{\"ok\":true}");
}

void WSoftStatusService::readHub(AsyncWebServerRequest* request) {
  sendHub(request, 200, false, nullptr);
}

// {"action":"connect","code":"<pairing key>"} or {"action":"disconnect"}.
void WSoftStatusService::updateHub(AsyncWebServerRequest* request, JsonVariant& json) {
  const char* action = json["action"] | "";
  if (strcmp(action, "connect") == 0) {
    WsoftHubCodeError error = hub_web_save(json["code"] | "");
    if (error != WSOFT_HUB_CODE_OK) {
      sendHub(request, 400, false, wsoft_hub_code_error_text(error));
      return;
    }
  } else if (strcmp(action, "disconnect") == 0) {
    hub_web_forget();
  } else {
    sendHub(request, 400, false, "Unknown action.");
    return;
  }
  // The Hub task reads the key once at boot, so restart once the reply has gone out.
  request->onDisconnect(RestartService::restartNow);
  sendHub(request, 200, true, nullptr);
}

void WSoftStatusService::handleDjb(AsyncWebServerRequest* request, JsonVariant& json) {
  if (!scale_rs485() || strcmp(weighings_source(), "loadcell") == 0) {
    request->send(409,
                  "application/json",
                  "{\"error\":\"NO_CARD\",\"message\":\"No weighing card: the scale is not on the RS485 junction box.\"}");
    return;
  }
  if (!json.is<JsonObject>()) {
    request->send(400, "application/json", "{\"ok\":false,\"error\":\"json\"}");
    return;
  }
  JsonObject body = json.as<JsonObject>();
  const char* op = body["op"] | "";
  const char* field = body["field"] | "";
  bool has_channel = body.containsKey("channel");
  int channel = body["channel"] | 0;
  bool has_value = body.containsKey("value");
  long raw_value = 0;
  if (has_value) {
    if (!body["value"].is<long>() && !body["value"].is<int>()) {
      request->send(400, "application/json", "{\"ok\":false,\"error\":\"bad_value\"}");
      return;
    }
    raw_value = body["value"].as<long>();
  }

  WsoftDjbPlan plan;
  if (!wsoft_djb_plan(op, field, channel, has_channel, (int32_t)raw_value, has_value, &plan)) {
    char message[80];
    snprintf(message, sizeof message, "{\"ok\":false,\"error\":\"%s\"}", plan.error);
    request->send(400, "application/json", message);
    return;
  }

  WsoftDjbResult result;
  bool finished = wsoft_screen_djb(&plan, &result, 2000);
  int code = 200;
  if (!finished) {
    code = strcmp(result.error, "busy") == 0 ? 409 : 504;
  } else if (!result.ok && !result.sent) {
    code = 409;
  }

  AsyncJsonResponse* response = new AsyncJsonResponse(false, 768);
  JsonObject root = response->getRoot().to<JsonObject>();
  root["ok"] = finished && result.ok;
  root["sent"] = result.sent;
  if (result.error[0]) root["error"] = result.error;
  if (finished) {
    root["slave"] = result.slave;
    root["doc"] = result.doc;
    root["pdu"] = result.pdu;
    root["command"] = result.command;
    root["value"] = (long)result.value;
    root["request_hex"] = result.request_hex;
    root["reply_hex"] = result.reply_hex;
    if (result.exception) root["exception"] = result.exception;
    if (result.alarm_valid) {
      char hex[9];
      snprintf(hex, sizeof hex, "%08lX", (unsigned long)result.alarm_raw);
      root["alarm_raw"] = (long)result.value;
      root["alarm_raw_hex"] = hex;
      JsonObject bits = root.createNestedObject("alarm_bits");
      bits["parameter_changed"] = result.alarm.parameter_changed;
      bits["software_match"] = result.alarm.software_match;
      bits["adc_failure"] = result.alarm.adc_failure;
      bits["over_range"] = result.alarm.over_range;
      bits["eeprom"] = result.alarm.eeprom;
    }
  }
  response->setCode(code);
  response->setLength();
  request->send(response);
}

// The load cell state for the Calibrate page. error / message are set on a refused change.
void WSoftStatusService::sendLoadcell(AsyncWebServerRequest* request, int code, const char* error, const char* message) {
  LoadcellInfo info;
  loadcell_info(&info);
  AsyncJsonResponse* response = new AsyncJsonResponse(false, 1024);
  JsonObject root = response->getRoot().to<JsonObject>();
  root["ok"] = error == nullptr;
  if (error != nullptr) root["error"] = error;
  if (message != nullptr) root["message"] = message;
  root["active"] = info.started;
  // The pins the board reads the HX711 on (null when the source is not the load cell).
  if (info.started) {
    root["dt_pin"] = info.dt_pin;
    root["sck_pin"] = info.sck_pin;
  } else {
    root["dt_pin"] = nullptr;
    root["sck_pin"] = nullptr;
  }
  root["present"] = info.present;
  if (info.have_raw) root["raw"] = (long)info.raw;
  else root["raw"] = nullptr;
  root["calibrated"] = info.calibrated;
  root["zero_set"] = info.cal.zero_set;
  if (info.cal.zero_set) root["zero_raw"] = (long)info.cal.zero_raw;
  else root["zero_raw"] = nullptr;
  root["span_set"] = info.cal.span_set;
  root["decimals"] = info.cal.decimals;
  root["unit"] = info.cal.unit == 3 ? "g" : "kg";
  root["step"] = info.cal.step;
  root["filter"] = info.cal.filter;
  root["zero_track"] = info.cal.zero_track;
  root["drift_guard"] = info.cal.drift_guard;
  root["drift_offset"] = (long)info.drift_offset;
  root["drift_holding"] = info.drift_holding;
  root["zero_offset"] = (long)info.zero_offset;
  root["rate"] = (unsigned long)info.rate;
  // How far the last counts are apart, in tenths of a division: the page shows it as "Noise".
  if (info.have_noise) root["noise_tenths"] = (long)info.noise_tenths;
  else root["noise_tenths"] = nullptr;
  if (info.cal.span_set) root["test_weight_digits"] = (long)info.cal.span_value;
  else root["test_weight_digits"] = nullptr;
  if (info.have_weight) root["weight_digits"] = (long)info.value;
  else root["weight_digits"] = nullptr;
  root["approval_on"] = approval_on();
  response->setCode(code);
  response->setLength();
  request->send(response);
}

void WSoftStatusService::readLoadcell(AsyncWebServerRequest* request) {
  sendLoadcell(request, 200, nullptr, nullptr);
}

// "kg" is 1, "g" is 3 (the card's unit codes); anything else is 0, which the load cell refuses.
static int loadcell_unit_code(const char* unit) {
  return strcmp(unit, "kg") == 0 ? 1 : strcmp(unit, "g") == 0 ? 3 : 0;
}

void WSoftStatusService::updateLoadcell(AsyncWebServerRequest* request, JsonVariant& json) {
  LoadcellInfo info;
  loadcell_info(&info);
  if (!info.started) {
    sendLoadcell(request, 409, "not_loadcell", "This board is not set to a load cell. Choose it in Settings first.");
    return;
  }
  // A calibration changes what the scale shows: like the junction box, only with Approval off.
  if (approval_on()) {
    sendLoadcell(request, 409, "approval_on", "Approval is ON. Switch Approval off before calibrating.");
    return;
  }
  if (!json.is<JsonObject>()) {
    sendLoadcell(request, 400, "json", "The request was not understood.");
    return;
  }
  JsonObject body = json.as<JsonObject>();
  Authentication auth = _securityManager->authenticateRequest(request);
  String who = auth.authenticated && auth.user != nullptr && auth.user->username.length() ? auth.user->username : String("web");
  const char* action = body["action"] | "";
  WsoftLoadcellError error;
  if (strcmp(action, "zero") == 0) {
    error = loadcell_set_zero(who.c_str());
  } else if (strcmp(action, "span") == 0) {
    int32_t value = 0;
    int decimals = 0;
    const char* unit = body["unit"] | "kg";
    int unit_code = loadcell_unit_code(unit);
    if (!wsoft_parse_weight_text(body["weight"] | "", &value, &decimals)) error = WSOFT_LOADCELL_BAD_WEIGHT;
    else error = loadcell_set_span(value, decimals, unit_code, who.c_str());
  } else if (strcmp(action, "format") == 0) {
    // The scale setup: unit, digits after the point, the division in the last digit and the
    // filter (0 off .. 3 high) and auto zero (0 off, 1..3 divisions); each left as it is when
    // the page does not send it.
    const char* unit = body["unit"] | "";
    int unit_code = loadcell_unit_code(unit);
    if (!body["decimals"].is<int>()) error = WSOFT_LOADCELL_BAD_DECIMALS;
    else if (!body["step"].is<int>()) error = WSOFT_LOADCELL_BAD_STEP;
    else if (!body["filter"].isNull() && !body["filter"].is<int>()) error = WSOFT_LOADCELL_BAD_FILTER;
    else if (!body["zero_track"].isNull() && !body["zero_track"].is<int>()) error = WSOFT_LOADCELL_BAD_ZERO_TRACK;
    else if (!body["drift_guard"].isNull() && !body["drift_guard"].is<int>()) error = WSOFT_LOADCELL_BAD_DRIFT_GUARD;
    else
      error = loadcell_set_format(body["decimals"].as<int>(), unit_code, body["step"].as<int>(),
                                  body["filter"] | info.cal.filter, body["zero_track"] | info.cal.zero_track,
                                  body["drift_guard"] | info.cal.drift_guard,
                                  who.c_str());
    if (error == WSOFT_LOADCELL_OK) {
      // Now, not at the next poll: a Max saved right after this is checked against the new e.
      loadcell_info(&info);
      scale_set_card(info.cal.step, info.cal.decimals, info.cal.unit);
    }
  } else {
    sendLoadcell(request, 400, "action", "Unknown action.");
    return;
  }
  if (error != WSOFT_LOADCELL_OK) {
    sendLoadcell(request, error == WSOFT_LOADCELL_NO_READING ? 409 : 400, wsoft_loadcell_error_code(error),
                 wsoft_loadcell_error_text(error));
    return;
  }
  sendLoadcell(request, 200, nullptr, nullptr);
}

void WSoftStatusService::begin() {
  WsoftScreenSource source = _settingsService->writerMode()                             ? WSOFT_SCREEN_WRITER
                              : _settingsService->source() == WSOFT_SOURCE_LOADCELL ? WSOFT_SCREEN_LOADCELL
                              : _settingsService->source() == WSOFT_SOURCE_RS232    ? WSOFT_SCREEN_RS232
                                                                                    : WSOFT_SCREEN_RS485;
  Serial.println(source == WSOFT_SCREEN_WRITER  ? F("[WSoft] Starting W-Soft screen (Writer: weight from a weigh board)...")
                 : source == WSOFT_SCREEN_LOADCELL ? F("[WSoft] Starting W-Soft screen (load cell on an HX711 board)...")
                 : source == WSOFT_SCREEN_RS232 ? F("[WSoft] Starting W-Soft screen (RS232 scale via the Serial reader)...")
                                                : F("[WSoft] Starting W-Soft screen (RS485 DJB on Serial1)..."));
  if (source == WSOFT_SCREEN_LOADCELL) {
    int dt = -1, sck = -1;
    _settingsService->loadcellPins(&dt, &sck);
    Serial.printf("[WSoft] HX711 pins: DT GPIO%d, SCK GPIO%d\n", dt, sck);
    wsoft_screen_set_loadcell_pins(dt, sck);
  }
  wsoft_screen_setup(source);
  xTaskCreatePinnedToCore(screenTask,
                          "wsoftScreen",
                          WSOFT_SCREEN_TASK_STACK,
                          nullptr,
                          WSOFT_SCREEN_TASK_PRIORITY,
                          nullptr,
                          WSOFT_SCREEN_TASK_CORE);
  _lastPublishMs = millis();
  _lastCleanupMs = millis();
  Serial.println(F("[WSoft] Screen task started"));
}

void WSoftStatusService::screenTask(void* param) {
  (void)param;
  for (;;) {
    wsoft_screen_loop();
    vTaskDelay(pdMS_TO_TICKS(WSOFT_SCREEN_TASK_DELAY_MS));
  }
}

String WSoftStatusService::feedJson() {
  WSoftSnapshot latest;
  wsoft_screen_snapshot(&latest);
  StaticJsonDocument<256> doc;
  JsonObject root = doc.to<JsonObject>();
  JsonObjectSink sink(root);
  wsoft_feed_write(latest, sink);
  // The product in use, so a Writer can follow it ("" = none). Always the Hi-Lo pick, also in
  // auto pack mode (Hub ADR 0012): this board then judges each load against the pack size it
  // picked for that load (packing.h), but a Writer keeps following the Hi-Lo pick, so its screen
  // and relays show that product, not the pack size.
  WsoftHiloProduct product;
  root["product"] = hilo_current(&product) ? String(product.code) : String();
  // For a Writer's screen: what stops a save here, and the newest Save result (save_n counts
  // them, so a Writer shows each one once). Numbers are WsoftSaveResult values.
  WeighingsInfo weigh;
  weighings_info(&weigh);
  root["save_waiting"] = (int)weigh.waiting;
  root["save_n"] = weighings_result_count();
  root["save_result"] = (int)weigh.last_result;
  String json;
  serializeJson(doc, json);
  return json;
}

void WSoftStatusService::loop() {
  unsigned long now = millis();

  if (now - _lastCleanupMs >= WSOFT_STATUS_WS_CLEANUP_MS) {
    _lastCleanupMs = now;
    _webSocket.cleanupClients();
    _feedSocket.cleanupClients();
  }

  // Every WSOFT_FEED_MS, also when the weight holds still: a Writer takes a quiet feed as
  // a lost weigh board after 3 s.
  if (now - _lastFeedMs >= WSOFT_FEED_MS) {
    _lastFeedMs = now;
    if (_feedSocket.count() > 0) _feedSocket.textAll(feedJson());
  }

  if (now - _lastPublishMs < _settingsService->publishIntervalMs()) {
    return;
  }
  _lastPublishMs = now;

  WSoftSnapshot latest;
  wsoft_screen_snapshot(&latest);
  update(
      [&](WSoftStatus& status) {
        bool changed = !sameView(status.snapshot, latest);
        status.snapshot = latest;
        return changed ? StateUpdateResult::CHANGED : StateUpdateResult::UNCHANGED;
      },
      "wsoft_screen");
}

void WSoftStatusService::configureMqtt() {
#if FT_ENABLED(FT_MQTT)
  String topic = _settingsService->mqttStatusTopic();
  String discovery = topic.length() ? "homeassistant/sensor/" + _settingsService->mqttUniqueId() + "/weight/config" : "";
  if (_mqttClient->connected()) {
    // An empty retained message removes the old state and the Home Assistant entity.
    if (_statusTopic.length() && _statusTopic != topic) {
      _mqttClient->publish(_statusTopic.c_str(), 0, true, "");
    }
    if (_discoveryTopic.length() && _discoveryTopic != discovery) {
      _mqttClient->publish(_discoveryTopic.c_str(), 0, true, "");
    }
    _statusTopic = topic;
    _discoveryTopic = discovery;
    if (topic.length()) publishDiscovery(topic);
    Serial.printf("[WSoft] MQTT status topic: %s\n", topic.length() ? topic.c_str() : "(off)");
  }
  _mqttPub.setPubTopic(topic);
#endif
}

#if FT_ENABLED(FT_MQTT)
// Home Assistant auto-discovery, like the LED example: one weight sensor in grams.
// weight_g is null when there is no valid, fresh weight, so the entity shows unknown.
void WSoftStatusService::publishDiscovery(const String& statusTopic) {
  DynamicJsonDocument doc(512);
  doc["name"] = _settingsService->mqttName();
  doc["unique_id"] = _settingsService->mqttUniqueId();
  doc["stat_t"] = statusTopic;
  doc["unit_of_meas"] = "g";
  doc["dev_cla"] = "weight";
  doc["stat_cla"] = "measurement";
  doc["val_tpl"] = "{{ value_json.weight_g }}";
  String payload;
  serializeJson(doc, payload);
  _mqttClient->publish(_discoveryTopic.c_str(), 0, true, payload.c_str());
}
#else
void WSoftStatusService::publishDiscovery(const String&) {}
#endif

#endif  // FT_WSOFT
