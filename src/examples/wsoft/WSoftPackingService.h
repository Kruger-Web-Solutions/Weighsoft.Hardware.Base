#ifndef WSoftPackingService_h
#define WSoftPackingService_h

#include <Features.h>
#if FT_ENABLED(FT_WSOFT)

// Pack sizes on the board's web page (W-Soft > Live, read-only). The Hub sets them on the scale's
// page (Hub ADR 0012) and the board pulls them (lib/wsoft_esp/src/packing.h).
//   GET /rest/wsoftPacking  (logged in)
//     {"active":bool,"auto":bool,"steady_s":n,
//      "sizes":[{"code","name","target_g","low_g","high_g","count"}],
//      "packer":{"code","name"}|null,"current":"CODE"|null,"last_ok_s":n|null,"hub_has_packing":bool}
//   active = auto pack mode (auto on and at least one size); count = packs saved in that size since
//   the board started; current = the size picked for the weight now; last_ok_s = seconds since the
//   last good fetch from the Hub (null: none since the board started); hub_has_packing = false after
//   the Hub answered 401, 403 or 404 (a Hub without pack sizes).

#include <AsyncJson.h>
#include <ESPAsyncWebServer.h>
#include <SecurityManager.h>

#define WSOFT_PACKING_ENDPOINT_PATH "/rest/wsoftPacking"

class WSoftPackingService {
 public:
  WSoftPackingService(AsyncWebServer* server, SecurityManager* securityManager);

 private:
  void read(AsyncWebServerRequest* request);
};

#endif  // FT_WSOFT
#endif
