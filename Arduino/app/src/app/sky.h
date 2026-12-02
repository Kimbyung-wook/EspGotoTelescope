// Fill the Moon / tracking-target / tube fields of Telemetry from the position and
// time in use (Telemetry::obs; see loop_logic.h). Shared by app.ino and
// the UI simulator.
#pragma once
#include "app_state.h"
#include "../astro/target_tracker.h"
#include "../location/location.h"
#include "../util/angles.h"
#include <math.h>

namespace app {

namespace detail {
inline bool known(const Telemetry& t) { return t.obs.loc_source != loc::SRC_NONE && t.obs.time_source != loc::TIME_NONE; }
inline astro::Observer observer(const Telemetry& t) { return astro::Observer{t.obs.lat_deg, t.obs.lon_deg, t.obs.alt_m}; }
inline bool trackerUpdate(astro::TargetTracker& tr, const Telemetry& t) {
  return tr.updateJd(t.now_ms, known(t), t.obs.jd_ut, observer(t));
}
// One tracker result into a SkyBody (keeps the last values while it is invalid)
inline bool fillBody(const astro::TargetTracker& tracker, SkyBody& b) {
  b.valid = tracker.valid();
  if (!b.valid) return false;
  const astro::TargetState& s = tracker.state();
  b.ra_deg = s.topo.ra_deg;
  b.dec_deg = s.topo.dec_deg;
  b.ha_deg = s.ha_deg;
  b.alt_deg = s.hor.alt_deg;
  b.az_deg = s.hor.az_deg;
  b.dist = s.topo.dist;
  b.rate_arcsec_s = s.ha_rate_arcsec_s;
  return true;
}
}  // namespace detail

// Moon (also the lunar tracking rate). Returns true when a new state was computed.
inline bool updateMoonTelemetry(astro::TargetTracker& tracker, Telemetry& t) {
  tracker.setTarget(astro::Target::Moon);
  const bool fresh = detail::trackerUpdate(tracker, t);
  detail::fillBody(tracker, t.moon);
  return fresh;
}

// Target screen: the target chosen in UiState::cfg.track_target.
inline bool updateTargetTelemetry(astro::TargetTracker& tracker, int target_index, Telemetry& t) {
  if (target_index < 0 || target_index >= astro::TARGET_COUNT) target_index = 0;
  tracker.setTarget(static_cast<astro::Target>(target_index));
  const bool fresh = detail::trackerUpdate(tracker, t);
  t.target_index = target_index;
  detail::fillBody(tracker, t.target);
  return fresh;
}

// Sync offset added to the mount HA/Dec from gravity (UiState sync fields)
struct ScopeSync {
  double dha_deg = 0.0, ddec_deg = 0.0;
  unsigned count = 0;                       // changed: take the answer nearest the target once
};

// Tube altitude (always), telescope RA/Dec and the Polaris hour angle (when the
// position and time are known), every frame (a few trig calls).
// Of the two mirror answers the one nearest the answer shown last is kept
// (continuity). Without one (first frame, or after position/time was lost) or right
// after a Sync, the one nearest the chosen target, else the meridian.
inline bool updateScopeTelemetry(Telemetry& t, int optical_axis, int dec_axis,
                                 const ScopeSync& sync = ScopeSync()) {
  double up[3];
  astro::upInTubeFromRollPitch(t.imu.roll_est_deg, t.imu.pitch_est_deg, optical_axis, dec_axis, up);
  const double u0 = up[0] > 1.0 ? 1.0 : (up[0] < -1.0 ? -1.0 : up[0]);
  t.scope.tube_alt_deg = asin(u0) * util::kRadToDeg;
  const bool had_last = t.scope.have_last;
  const double last_ha = t.scope.ha_deg, last_dec = t.scope.dec_deg;
  t.scope.valid = false;
  t.scope.cand_valid = false;
  t.scope.polaris_valid = false;
  if (!detail::known(t)) { t.scope.have_last = false; return false; }
  const double lst = astro::lstDeg(t.obs.jd_ut, t.obs.lon_deg);
  t.scope.polaris_ha_deg = astro::polarisHaDeg(t.obs.jd_ut, t.obs.lon_deg);
  t.scope.polaris_valid = t.obs.lat_deg > 0.0;            // Polaris: northern sky only
  astro::MountPose c[2];
  if (!astro::poseCandidatesFromUp(up, t.obs.lat_deg, c)) return false;   // keeps the last answer
  // hint, as mount HA/Dec
  double hint_ha, hint_dec;
  const bool new_sync = sync.count != t.scope.sync_seen;
  t.scope.sync_seen = sync.count;
  if (had_last && !new_sync) { hint_ha = last_ha; hint_dec = last_dec; }
  else if (t.target.valid)   { hint_ha = t.target.ha_deg; hint_dec = t.target.dec_deg; }
  else                       { hint_ha = 0.0; hint_dec = t.obs.lat_deg - 45.0; }   // the meridian
  int best = 0;
  double best_sep = 1e9, ha[2], dec[2];
  for (int k = 0; k < 2; k++) {
    t.scope.cand_ha_deg[k] = c[k].ha_deg;
    t.scope.cand_dec_deg[k] = c[k].dec_deg;
    ha[k] = astro::wrap180(c[k].ha_deg + sync.dha_deg);
    dec[k] = c[k].dec_deg + sync.ddec_deg;
    if (dec[k] > 90.0) dec[k] = 90.0;
    if (dec[k] < -90.0) dec[k] = -90.0;
    const double sep = astro::separationDeg(ha[k], dec[k], hint_ha, hint_dec);
    if (sep < best_sep) { best_sep = sep; best = k; }
  }
  t.scope.cand_valid = true;
  t.scope.ha_deg = ha[best];
  t.scope.dec_deg = dec[best];
  t.scope.ra_deg = astro::wrap360(lst - ha[best]);
  t.scope.valid = true;
  t.scope.have_last = true;
  return true;
}

// Sync: the tube is on the target. Takes the mirror answer nearest the target and
// keeps the difference as the offset. False without a target or a tube answer.
inline bool syncToTarget(const Telemetry& t, UiState& st) {
  if (!t.target.valid || !t.scope.cand_valid) return false;
  int best = 0;
  double best_sep = 1e9;
  for (int k = 0; k < 2; k++) {
    const double sep = astro::separationDeg(t.scope.cand_ha_deg[k], t.scope.cand_dec_deg[k],
                                            t.target.ha_deg, t.target.dec_deg);
    if (sep < best_sep) { best_sep = sep; best = k; }
  }
  st.sync_dha_deg = (float)astro::wrap180(t.target.ha_deg - t.scope.cand_ha_deg[best]);
  st.sync_ddec_deg = (float)(t.target.dec_deg - t.scope.cand_dec_deg[best]);
  st.synced = true;
  st.sync_count++;
  return true;
}

}  // namespace app
