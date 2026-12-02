#include <Features.h>
#if FT_ENABLED(FT_WSOFT)

#include <examples/wsoft/WSoftPackingService.h>

#include <memory>
#include <new>

#include <packing.h>

// At most, on the board (16-byte slots): 9 keys + 8 sizes + 8 x 6 keys + the packer's 2 + the
// misses' 2 + 1 = 70 slots (1120 B), plus every text copied in at full length (8 codes and names,
// the packer's code and name, current: 579 B) = 1699 B. 2 KB leaves room.
static const size_t PACKING_JSON_SIZE = 2048;

namespace {

void sendError(AsyncWebServerRequest* request, int code, const char* error, const char* message) {
  AsyncJsonResponse* response = new (std::nothrow) AsyncJsonResponse(false, 256);
  if (response == nullptr) {  // no memory even for the words: the status alone
    request->send(code);
    return;
  }
  JsonObject root = response->getRoot().to<JsonObject>();
  root["error"] = error;
  root["message"] = message;
  response->setCode(code);
  response->setLength();
  request->send(response);
}

// ArduinoJson 6 (platformio.ini pins >=6.0.0,<7.0.0) keeps a const char* as a pointer but copies a
// char*. The info the texts come from is freed before the answer is sent, so every text goes in as
// a char* (copied).
char* copied(const char* text) { return const_cast<char*>(text); }

void sendPacking(AsyncWebServerRequest* request) {
  // For this request only, on the heap (about 0.7 KB): off the web task's stack, and the yellow
  // board has no static RAM to spare. No memory: 503, and the page asks again.
  std::unique_ptr<PackingInfo> info_p(new (std::nothrow) PackingInfo());
  if (!info_p) {
    sendError(request, 503, "NO_MEMORY", "The board is short of memory. Try again in a moment.");
    return;
  }
  PackingInfo& info = *info_p;
  packing_info(&info);

  // The answer and its 2 KB document: no memory for either is a 503 too, never an empty 200.
  AsyncJsonResponse* response = new (std::nothrow) AsyncJsonResponse(false, PACKING_JSON_SIZE);
  JsonObject root = response != nullptr ? response->getRoot().to<JsonObject>() : JsonObject();
  if (root.isNull()) {
    delete response;
    sendError(request, 503, "NO_MEMORY", "The board is short of memory. Try again in a moment.");
    return;
  }
  root["active"] = info.active;
  root["auto"] = info.cfg.auto_on;
  root["steady_s"] = (unsigned)info.cfg.steady_s;
  JsonArray sizes = root.createNestedArray("sizes");
  size_t count = info.cfg.count <= WSOFT_PACKING_MAX ? info.cfg.count : WSOFT_PACKING_MAX;
  for (size_t i = 0; i < count; i++) {
    const WsoftHiloProduct& p = info.cfg.sizes[i];
    JsonObject row = sizes.createNestedObject();
    row["code"] = copied(p.code);
    row["name"] = copied(p.name);
    row["target_g"] = p.target_g;
    row["low_g"] = p.low_g;
    row["high_g"] = p.high_g;
    row["count"] = info.counts[i];
  }
  // Misses since the board started (Hub ADR 0013): bags saved outside every size as they came off.
  JsonObject misses = root.createNestedObject("misses");
  misses["low"] = info.misses_low;
  misses["high"] = info.misses_high;
  if (info.cfg.has_packer) {
    JsonObject packer = root.createNestedObject("packer");
    packer["code"] = copied(info.cfg.packer_code);
    packer["name"] = copied(info.cfg.packer_name);
  } else {
    root["packer"] = (const char*)nullptr;
  }
  if (info.has_current) {
    root["current"] = copied(info.current);
  } else {
    root["current"] = (const char*)nullptr;
  }
  if (info.has_ok) {
    root["last_ok_s"] = info.last_ok_s;
  } else {
    root["last_ok_s"] = (const char*)nullptr;
  }
  root["hub_has_packing"] = info.hub_has_packing;
  response->setCode(200);
  response->setLength();
  request->send(response);
}

}  // namespace

WSoftPackingService::WSoftPackingService(AsyncWebServer* server, SecurityManager* securityManager) {
  server->on(WSOFT_PACKING_ENDPOINT_PATH,
             HTTP_GET,
             securityManager->wrapRequest(std::bind(&WSoftPackingService::read, this, std::placeholders::_1),
                                          AuthenticationPredicates::IS_AUTHENTICATED));
}

void WSoftPackingService::read(AsyncWebServerRequest* request) {
  sendPacking(request);
}

#endif  // FT_WSOFT
