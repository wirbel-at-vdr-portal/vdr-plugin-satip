/*
 * server.c: SAT>IP plugin for the Video Disk Recorder
 *
 * See the README file for copyright information and how to reach the author.
 *
 */

#include <vdr/sources.h>

#include "config.h"
#include "common.h"
#include "log.h"
#include "server.h"

// --- cSatipFrontend ---------------------------------------------------------

cSatipFrontend::cSatipFrontend(const int indexP, const char *descriptionP)
: indexM(indexP),
  sourceM(0),
  transponderM(0),
  deviceIdM(-1),
  pinnedM(false),
  descriptionM(descriptionP)
{
  memset(sourcesM, 0, sizeof(sourcesM));
}

cSatipFrontend::~cSatipFrontend()
{
}

bool cSatipFrontend::AddSource(int sourceP)
{
  for (unsigned int i = 0; i < ELEMENTS(sourcesM); ++i) {
      if (sourcesM[i] == sourceP)
         return true;
      if (!sourcesM[i]) {
         sourcesM[i] = sourceP;
         return true;
         }
      }
  return false;
}

bool cSatipFrontend::ProvidesSource(int sourceP)
{
  if (!HasSources())
     return true;
  for (unsigned int i = 0; (i < ELEMENTS(sourcesM)) && sourcesM[i]; ++i) {
      if (sourcesM[i] == sourceP)
         return true;
      }
  return false;
}

// --- cSatipFrontends --------------------------------------------------------

bool cSatipFrontends::Matches(int deviceIdP, int sourceP, int transponderP, int *frontendP)
{
  for (cSatipFrontend *f = First(); f; f = Next(f)) {
      if (f->Attached() && (f->DeviceId() == deviceIdP) && f->IsTunedTo(sourceP, transponderP)) {
         if (frontendP)
            *frontendP = f->RequestId();
         return true;
         }
      }
  return false;
}

cSatipFrontend *cSatipFrontends::Assign(int deviceIdP, int sourceP, int transponderP, int *frontendP)
{
  cSatipFrontend *tmp = NULL;
  // Prefer the one the device already holds
  for (cSatipFrontend *f = First(); f; f = Next(f)) {
      if (!f->ProvidesSource(sourceP))  // frontend is not wired to this source
         continue;
      if (f->DeviceId() == deviceIdP) {
         tmp = f;
         break;
         }
      if (!f->Attached()) {
         tmp = f;
         }
      }
  if (tmp) {
     tmp->SetTransponder(sourceP, transponderP);
     // Reserve it for the device now: the tuner thread connects later, and with fe= pinning
     // a second device must not be handed the same frontend in between.
     tmp->Attach(deviceIdP);
     if (frontendP)
        *frontendP = tmp->RequestId();
     dbg_chan_switch("%s assigned TP %d (%s) to %s/#%d", __PRETTY_FUNCTION__, transponderP, *cSource::ToString(sourceP), *tmp->Description(), tmp->Index());
     return tmp;
     }
  return NULL;
}

bool cSatipFrontends::CanAssign(int deviceIdP, int sourceP)
{
  for (cSatipFrontend *f = First(); f; f = Next(f)) {
      if (f->ProvidesSource(sourceP) && (!f->Attached() || (f->DeviceId() == deviceIdP)))
         return true;
      }
  return false;
}

cSatipFrontend *cSatipFrontends::Attach(int deviceIdP, int sourceP, int transponderP)
{
  cSatipFrontend *tmp = NULL;
  for (cSatipFrontend *f = First(); f; f = Next(f)) {
      // never take over a frontend another device holds: with fe= pinning it is that device's tuner
      if (f->IsTunedTo(sourceP, transponderP) && (!f->Attached() || (f->DeviceId() == deviceIdP))) {
         tmp = f;
         if (f->DeviceId() == deviceIdP) {
            break;
            }
         }
      }

  if (tmp) {
     tmp->Attach(deviceIdP);
     dbg_chan_switch("%s attached deviceId %d (TP %d) to %s/#%d", __PRETTY_FUNCTION__, deviceIdP, transponderP, *tmp->Description(), tmp->Index());
     return tmp;
     }
  error("%s no Frontend found for attaching deviceID %d (TP %d)", __PRETTY_FUNCTION__, deviceIdP, transponderP);
  return NULL;
}

bool cSatipFrontends::Detach(int deviceIdP)
{
  // A device holds at most one frontend; free whatever it holds, whatever it was tuned to.
  bool result = false;
  for (cSatipFrontend *f = First(); f; f = Next(f)) {
      if (f->DeviceId() == deviceIdP) {
         f->Detach(deviceIdP);
         dbg_chan_switch("%s detached deviceID %d from %s/#%d", __PRETTY_FUNCTION__, deviceIdP, *f->Description(), f->Index());
         result = true;
         }
      }
  return result;
}

void cSatipFrontends::Release(int deviceIdP, cSatipFrontend *keepP)
{
  // A device uses one frontend at a time: when it retunes within its session to a
  // frontend wired to another source, the frontend it used before is free again.
  for (cSatipFrontend *f = First(); f; f = Next(f)) {
      if ((f != keepP) && (f->DeviceId() == deviceIdP)) {
         f->Detach(deviceIdP);
         dbg_chan_switch("%s released deviceID %d from %s/#%d", __PRETTY_FUNCTION__, deviceIdP, *f->Description(), f->Index());
         }
      }
}

bool cSatipFrontends::Bind(int indexP, int sourceP)
{
  bool result = false;
  for (cSatipFrontend *f = First(); f; f = Next(f)) {
      if (f->Index() == indexP)
         result = f->AddSource(sourceP);
      }
  // Once one frontend is bound, all of them are requested by number: otherwise
  // the server could hand a bound frontend to a request for another source.
  if (result) {
     for (cSatipFrontend *f = First(); f; f = Next(f))
         f->Pin();
     }
  return result;
}

// --- cSatipServer -----------------------------------------------------------

cSatipServer::cSatipServer(const char *srcAddressP, const char *addressP, const int portP, const char *modelP, const char *filtersP, const char *descriptionP, const int quirkP)
: srcAddressM((srcAddressP && *srcAddressP) ? srcAddressP : ""),
  addressM((addressP && *addressP) ? addressP : "0.0.0.0"),
  modelM((modelP && *modelP) ? modelP : "DVBS-1"),
  filtersM((filtersP && *filtersP) ? filtersP : ""),
  descriptionM(!isempty(descriptionP) ? descriptionP : "MyBrokenHardware"),
  quirksM(""),
  portM(portP),
  quirkM(quirkP),
  hasCiM(false),
  activeM(true),
  createdM(time(NULL)),
  lastSeenM(0)
{
  memset(sourceFiltersM, 0, sizeof(sourceFiltersM));
  if (!isempty(*filtersM)) {
     char *s, *p = strdup(*filtersM);
     char *r = strtok_r(p, ",", &s);
     unsigned int i = 0;
     bool bound = false;
     while (r) {
           char *fe = strchr(r, '@');  // "S19.2E@1-2": source wired to frontends 1 and 2 only
           if (fe) {
              *fe = 0;
              bound = true;
              }
           int t = cSource::FromString(skipspace(r));
           if (t && i < ELEMENTS(sourceFiltersM))
              sourceFiltersM[i++] = t;
           r = strtok_r(NULL, ",", &s);
           }
     if (i) {
        filtersM = "";
        for (unsigned int j = 0; j < i; ++j)
            filtersM = cString::sprintf("%s%s%s", *filtersM, isempty(*filtersM) ? "" : ",", *cSource::ToString(sourceFiltersM[j]));
        if (bound)
           filtersM = filtersP;
        dbg_parsing("%s filters=%s", __PRETTY_FUNCTION__, *filtersM);
        }
     FREE_POINTER(p);
     }
  if (!SatipConfig.GetDisableServerQuirks()) {
     // These devices contain a session id bug:
     // Inverto Airscreen Server IDL 400 ?
     // Elgato EyeTV Netstream 4Sat ?
     if (strstr(*descriptionM, "GSSBOX") ||                    // Grundig Sat Systems GSS.box DSI 400
         strstr(*descriptionM, "DIGIBIT") ||                   // Telestar Digibit R1
         strstr(*descriptionM, "Multibox-") ||                 // Inverto IDL-400s: Multibox-<MMAACC>:SAT>IP
         strstr(*descriptionM, "Triax SatIP Converter")        // Triax TSS 400
        )
        quirkM |= eSatipQuirkSessionId;
     // These devices contain support for RTP over TCP:
     if (strstr(*descriptionM, "minisatip") ||                 // minisatip server
         strstr(*descriptionM, "DVBViewer")                    // DVBViewer Media Server
        )
        quirkM |= eSatipQuirkRtpOverTcp;
     // These devices contain a play (add/delpids) parameter bug:
     if (strstr(*descriptionM, "FRITZ!WLAN Repeater DVB-C") || // FRITZ!WLAN Repeater DVB-C
         strstr(*descriptionM, "fritzdvbc")                    // FRITZ!WLAN Repeater DVB-C (old firmware)
        )
        quirkM |= eSatipQuirkPlayPids;
     // These devices contain a frontend locking bug:
     if (strstr(*descriptionM, "FRITZ!WLAN Repeater DVB-C") || // FRITZ!WLAN Repeater DVB-C
         strstr(*descriptionM, "fritzdvbc") ||                 // FRITZ!WLAN Repeater DVB-C (old firmware)
         strstr(*descriptionM, "Schwaiger Sat>IP Server")      // Schwaiger MS41IP
        )
        quirkM |= eSatipQuirkForceLock;
     // These devices support the X_PMT protocol extension:
     if (strstr(*descriptionM, "OctopusNet") ||                // Digital Devices OctopusNet
         strstr(*descriptionM, "minisatip")                    // minisatip server
        )
        quirkM |= eSatipQuirkCiXpmt;
     // These devices support the TNR protocol extension:
     if (strstr(*descriptionM, "DVBViewer")                    // DVBViewer Media Server
        )
        quirkM |= eSatipQuirkCiTnr;
     // These devices don't support auto-detection of pilot tones:
     if (strstr(*descriptionM, "GSSBOX") ||                    // Grundig Sat Systems GSS.box DSI 400
         strstr(*descriptionM, "DIGIBIT") ||                   // Telestar Digibit R1
         strstr(*descriptionM, "Multibox-") ||                 // Inverto IDL-400s: Multibox-<MMAACC>:SAT>IP
         strstr(*descriptionM, "Triax SatIP Converter") ||     // Triax TSS 400
         strstr(*descriptionM, "KATHREIN SatIP Server")        // Kathrein ExIP 414/E
        )
        quirkM |= eSatipQuirkForcePilot;
     // These devices require TEARDOWN before new PLAY command:
     if (strstr(*descriptionM, "FRITZ!WLAN Repeater DVB-C") || // FRITZ!WLAN Repeater DVB-C
         strstr(*descriptionM, "fritzdvbc")                    // FRITZ!WLAN Repeater DVB-C (old firmware)
        )
        quirkM |= eSatipQuirkTearAndPlay;
     }
  if ((quirkM & eSatipQuirkMask) & eSatipQuirkSessionId)
     quirksM = cString::sprintf("%s%sSessionId", *quirksM, isempty(*quirksM) ? "" : ",");
  if ((quirkM & eSatipQuirkMask) & eSatipQuirkPlayPids)
     quirksM = cString::sprintf("%s%sPlayPids", *quirksM, isempty(*quirksM) ? "" : ",");
  if ((quirkM & eSatipQuirkMask) & eSatipQuirkForceLock)
     quirksM = cString::sprintf("%s%sForceLock", *quirksM, isempty(*quirksM) ? "" : ",");
  if ((quirkM & eSatipQuirkMask) & eSatipQuirkRtpOverTcp)
     quirksM = cString::sprintf("%s%sRtpOverTcp", *quirksM, isempty(*quirksM) ? "" : ",");
  if ((quirkM & eSatipQuirkMask) & eSatipQuirkCiXpmt)
     quirksM = cString::sprintf("%s%sCiXpmt", *quirksM, isempty(*quirksM) ? "" : ",");
  if ((quirkM & eSatipQuirkMask) & eSatipQuirkCiTnr)
     quirksM = cString::sprintf("%s%sCiTnr", *quirksM, isempty(*quirksM) ? "" : ",");
  if ((quirkM & eSatipQuirkMask) & eSatipQuirkForcePilot)
     quirksM = cString::sprintf("%s%sForcePilot", *quirksM, isempty(*quirksM) ? "" : ",");
  dbg_parsing("%s description=%s quirks=%s", __PRETTY_FUNCTION__, *descriptionM, *quirksM);
  // These devices support external CI
  if (strstr(*descriptionM, "OctopusNet") ||            // Digital Devices OctopusNet
      strstr(*descriptionM, "minisatip") ||             // minisatip server
      strstr(*descriptionM, "DVBViewer")                // DVBViewer Media Server
     ) {
     hasCiM = true;
     }
  char *s, *p = strdup(*modelM);
  char *r = strtok_r(p, ",", &s);
  while (r) {
        char *c;
        if (c = strstr(r, "DVBS2-")) {
           int count = atoi(c + 6);
           for (int i = 1; i <= count; ++i)
               frontendsM[delsysDVBS2].Add(new cSatipFrontend(i, "DVB-S2"));
           }
        else if (c = strstr(r, "DVBT-")) {
           int count = atoi(c + 5);
           for (int i = 1; i <= count; ++i)
               frontendsM[delsysDVBT].Add(new cSatipFrontend(i, "DVB-T"));
           }
        else if (c = strstr(r, "DVBT2-")) {
           int count = atoi(c + 6);
           for (int i = 1; i <= count; ++i)
               frontendsM[delsysDVBT2].Add(new cSatipFrontend(i, "DVB-T2"));
           }
        else if (c = strstr(r, "DVBC-")) {
           int count = atoi(c + 5);
           for (int i = 1; i <= count; ++i)
               frontendsM[delsysDVBC].Add(new cSatipFrontend(i, "DVB-C"));
           }
        else if (c = strstr(r, "DVBC2-")) {
           int count = atoi(c + 6);
           for (int i = 1; i <= count; ++i)
               frontendsM[delsysDVBC2].Add(new cSatipFrontend(i, "DVB-C2"));
           }
        else if (c = strstr(r, "ATSC-")) {
           int count = atoi(c + 5);
           for (int i = 1; i <= count; ++i)
               frontendsM[delsysATSC].Add(new cSatipFrontend(i, "ATSC"));
           }
        r = strtok_r(NULL, ",", &s);
        }
  FREE_POINTER(p);
  if (strchr(*filtersM, '@'))
     BindFrontends(*filtersM);
}

void cSatipServer::BindFrontends(const char *filtersP)
{
  // "S19.2E@1-2,S28.2E@3+4": satellite frontends wired to one source each, e.g. one
  // LNB per input. Such a frontend is requested with "fe=" and only for its sources.
  char *s, *p = strdup(filtersP);
  char *r = strtok_r(p, ",", &s);
  while (r) {
        char *fe = strchr(r, '@');
        if (fe) {
           *fe++ = 0;
           int source = cSource::FromString(skipspace(r));
           if (!cSource::IsType(source, 'S')) {
              error("Frontend binding '%s@%s' ignored: only satellite sources can be bound", r, fe);
              }
           else {
              char *s2, *r2 = strtok_r(fe, "+", &s2);
              while (r2) {
                    int first = atoi(r2), last = first;
                    char *dash = strchr(r2, '-');
                    if (dash)
                       last = atoi(dash + 1);
                    for (int n = first; (n > 0) && (n <= last); ++n) {
                        if (frontendsM[delsysDVBS2].Bind(n, source)) {
                           dbg_parsing("%s DVB-S2 frontend #%d bound to %s", __PRETTY_FUNCTION__, n, *cSource::ToString(source));
                           }
                        else {
                           error("Frontend binding: no DVB-S2 frontend #%d for %s", n, *cSource::ToString(source));
                           }
                        }
                    r2 = strtok_r(NULL, "+", &s2);
                    }
              }
           }
        r = strtok_r(NULL, ",", &s);
        }
  FREE_POINTER(p);
}

cSatipServer::~cSatipServer()
{
}

int cSatipServer::Compare(const cListObject &listObjectP) const
{
  const cSatipServer *s = (const cSatipServer *)&listObjectP;
  int result = strcasecmp(*addressM, *s->addressM);
  if (!result) {
     result = strcasecmp(*modelM, *s->modelM);
     if (!result)
        result = strcasecmp(*descriptionM, *s->descriptionM);
     }
  return result;
}

bool cSatipServer::IsValidSource(int sourceP)
{
  if (sourceFiltersM[0]) {
     for (unsigned int i = 0; i < ELEMENTS(sourceFiltersM); ++i) {
         if (sourceP == sourceFiltersM[i]) {
            return true;
            }
         }
     return false;
     }
  return true;
}

bool cSatipServer::Assign(int DeviceId, int Source, int DelSys, int Transponder, int* Frontend) {
  if (not IsValidSource(Source))
     return false;

  cSatipFrontend* f = nullptr;
  switch((char) (Source >> 24)) {
     case 'S':
        f = frontendsM[delsysDVBS2].Assign(DeviceId, Source, Transponder, Frontend);
        break;
     case 'T':
        if (DelSys != 0)
           f = frontendsM[delsysDVBT2].Assign(DeviceId, Source, Transponder, Frontend);
        else if (not (f = frontendsM[delsysDVBT].Assign(DeviceId, Source, Transponder, Frontend)))
           f = frontendsM[delsysDVBT2].Assign(DeviceId, Source, Transponder, Frontend);
        break;
     case 'C':
        if (DelSys != 0)
           f = frontendsM[delsysDVBC2].Assign(DeviceId, Source, Transponder, Frontend);
        else if (not (f = frontendsM[delsysDVBC].Assign(DeviceId, Source, Transponder, Frontend)))
           f = frontendsM[delsysDVBC2].Assign(DeviceId, Source, Transponder, Frontend);
        break;
     case 'A':
        f = frontendsM[delsysATSC].Assign(DeviceId, Source, Transponder, Frontend);
        break;
     default:;
     }
  if (not f) {
     error("no assignable frontend found [device %u]", DeviceId);
     return false;
     }
  // a device uses one frontend at a time: the one it held before (maybe on another source) is free now
  for (int i = 0; i < delsysCount; ++i)
      frontendsM[i].Release(DeviceId, f);
  return true;
}

bool cSatipServer::CanAssign(int DeviceId, int Source, int DelSys) {
  if (not IsValidSource(Source))
     return false;

  switch((char) (Source >> 24)) {
     case 'S':
        return frontendsM[delsysDVBS2].CanAssign(DeviceId, Source);
     case 'T':
        return (DelSys == 0 and frontendsM[delsysDVBT].CanAssign(DeviceId, Source)) ||
               frontendsM[delsysDVBT2].CanAssign(DeviceId, Source);
     case 'C':
        return (DelSys == 0 and frontendsM[delsysDVBC].CanAssign(DeviceId, Source)) ||
               frontendsM[delsysDVBC2].CanAssign(DeviceId, Source);
     case 'A':
        return frontendsM[delsysATSC].CanAssign(DeviceId, Source);
     default:;
     }
  return false;
}

bool cSatipServer::Matches(int Source) {
  if (not IsValidSource(Source))
     return false;

  switch((char) (Source >> 24)) {
     case 'S':
        return GetModulesDVBS2();
     case 'T':
        return GetModulesDVBT() || GetModulesDVBT2();
     case 'C':
        return GetModulesDVBC() || GetModulesDVBC2();
     case 'A':
        return GetModulesATSC();
     default:;
     }
  return false;
}

bool cSatipServer::Matches(int DeviceId, int Source, int DelSys, int Transponder, int* Frontend) {
  if (not IsValidSource(Source))
     return false;

  switch((char) (Source >> 24)) {
     case 'S':
        return frontendsM[delsysDVBS2].Matches(DeviceId, Source, Transponder, Frontend);
     case 'T':
        if (DelSys != 0)
           return frontendsM[delsysDVBT2].Matches(DeviceId, Source, Transponder, Frontend);
        else
           return frontendsM[delsysDVBT].Matches(DeviceId, Source, Transponder, Frontend) ||
                  frontendsM[delsysDVBT2].Matches(DeviceId, Source, Transponder, Frontend);
     case 'C':
        if (DelSys != 0)
           return frontendsM[delsysDVBC2].Matches(DeviceId, Source, Transponder, Frontend);
        else
           return frontendsM[delsysDVBC].Matches(DeviceId, Source, Transponder, Frontend) ||
                  frontendsM[delsysDVBC2].Matches(DeviceId, Source, Transponder, Frontend);
     case 'A':
        return frontendsM[delsysATSC].Matches(DeviceId, Source, Transponder, Frontend);
     }
  return false;
}

void cSatipServer::Attach(int deviceIdP, int sourceP, int transponderP)
{
  for (int i = 0; i < delsysCount; ++i) {
      cSatipFrontend *f = frontendsM[i].Attach(deviceIdP, sourceP, transponderP);
      if (f) {
         for (int j = 0; j < delsysCount; ++j)
             frontendsM[j].Release(deviceIdP, f);
         return;
         }
      }
}

void cSatipServer::Detach(int deviceIdP)
{
  for (int i = 0; i < delsysCount; ++i)
      frontendsM[i].Detach(deviceIdP);
}

int cSatipServer::GetModulesDVBS2(void)
{
  return frontendsM[delsysDVBS2].Count();
}

int cSatipServer::GetModulesDVBT(void)
{
  return frontendsM[delsysDVBT].Count();
}

int cSatipServer::GetModulesDVBT2(void)
{
  return frontendsM[delsysDVBT2].Count();
}

int cSatipServer::GetModulesDVBC(void)
{
  return frontendsM[delsysDVBC].Count();
}

int cSatipServer::GetModulesDVBC2(void)
{
  return frontendsM[delsysDVBC2].Count();
}

int cSatipServer::GetModulesATSC(void)
{
  return frontendsM[delsysATSC].Count();
}

// --- cSatipServers ----------------------------------------------------------

cSatipServer *cSatipServers::Find(cSatipServer *serverP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s->Compare(*serverP) == 0)
         return s;
      }
  return NULL;
}

cSatipServer *cSatipServers::Find(int sourceP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s->Matches(sourceP))
         return s;
      }
  return NULL;
}

cSatipServer *cSatipServers::Assign(int deviceIdP, int sourceP, int transponderP, int systemP, int *frontendP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s->IsActive() && s->Matches(deviceIdP, sourceP, systemP, transponderP, frontendP))
         return s;
      }
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s->IsActive() && s->Assign(deviceIdP, sourceP, systemP, transponderP, frontendP))
         return s;
      }
  return NULL;
}

bool cSatipServers::CanAssign(int deviceIdP, int sourceP, int systemP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s->IsActive() && s->CanAssign(deviceIdP, sourceP, systemP))
         return true;
      }
  return false;
}

cSatipServer *cSatipServers::Update(cSatipServer *serverP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s->Compare(*serverP) == 0) {
         s->Update();
         return s;
         }
      }
  return NULL;
}

void cSatipServers::Activate(cSatipServer *serverP, bool onOffP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         s->Activate(onOffP);
         break;
         }
      }
}

void cSatipServers::Attach(cSatipServer *serverP, int deviceIdP, int sourceP, int transponderP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         s->Attach(deviceIdP, sourceP, transponderP);
         break;
         }
      }
}

void cSatipServers::Detach(cSatipServer *serverP, int deviceIdP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         s->Detach(deviceIdP);
         break;
         }
      }
}

bool cSatipServers::IsQuirk(cSatipServer *serverP, int quirkP)
{
  bool result = false;
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         result = s->Quirk(quirkP);
         break;
         }
      }
  return result;
}

bool cSatipServers::HasCI(cSatipServer *serverP)
{
  bool result = false;
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         result = s->HasCI();
         break;
         }
      }
  return result;
}

void cSatipServers::Cleanup(uint64_t intervalMsP)
{
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (!intervalMsP || (s->LastSeen() > intervalMsP)) {
         info("Removing server %s (%s %s)", s->Description(), s->Address(), s->Model());
         Del(s);
         }
      }
}

cString cSatipServers::GetSrcAddress(cSatipServer *serverP)
{
  cString address = "";
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         address = s->SrcAddress();
         break;
         }
      }
  return address;
}

cString cSatipServers::GetAddress(cSatipServer *serverP)
{
  cString address = "";
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         address = s->Address();
         break;
         }
      }
  return address;
}

int cSatipServers::GetPort(cSatipServer *serverP)
{
  int port = SATIP_DEFAULT_RTSP_PORT;
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         port = s->Port();
         break;
         }
      }
  return port;
}

cString cSatipServers::GetString(cSatipServer *serverP)
{
  cString list = "";
  for (cSatipServer *s = First(); s; s = Next(s)) {
      if (s == serverP) {
         list = cString::sprintf("%s|%s|%s", s->Address(), s->Model(), s->Description());
         break;
         }
      }
  return list;
}

cString cSatipServers::List(void)
{
  cString list = "";
  for (cSatipServer *s = First(); s; s = Next(s))
      if (isempty(s->SrcAddress()))
         list = cString::sprintf("%s%c %s|%s|%s\n", *list, s->IsActive() ? '+' : '-', s->Address(), s->Model(), s->Description());
      else
         list = cString::sprintf("%s%c %s@%s|%s|%s\n", *list, s->IsActive() ? '+' : '-', s->SrcAddress(), s->Address(), s->Model(), s->Description());
  return list;
}

int cSatipServers::NumProvidedSystems(void)
{
  int count = 0;
  for (cSatipServer *s = First(); s; s = Next(s)) {
      // DVB-S2: qpsk, 8psk, 16apsk, 32apsk
      count += s->GetModulesDVBS2() * 4;
      // DVB-T: qpsk, qam16, qam64
      count += s->GetModulesDVBT() * 3;
      // DVB-T2: qpsk, qam16, qam64, qam256
      count += s->GetModulesDVBT2() * 4;
      // DVB-C: qam64, qam128, qam256
      count += s->GetModulesDVBC() * 3;
      // DVB-C2: qam16, qam32, qam64, qam128, qam256
      count += s->GetModulesDVBC2() * 5;
      // ATSC: 8vbs, 16vbs, qam256
      count += s->GetModulesATSC() * 3;
      }
  return count;
}
