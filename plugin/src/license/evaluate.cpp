// gFM Core – Lizenzmodul: Auswertung für License.Verify (siehe evaluate.h). Jede Regel entspricht einer Zeile der
// Referenz FileMakerReferenceEvaluator (Lizenzserver 2); Abweichungen sind Fehler, die PT4/PT5 zeigen.
#include "license/evaluate.h"

#include <algorithm>
#include <map>
#include <vector>

#include "license/claims.h"

namespace gfm::license {

namespace {

using V = json::Value;
using T = json::Value::Type;

V vstr(const std::string& s) {
    V v;
    v.type = T::String;
    v.s = s;
    return v;
}
V vint(long long n) {
    V v;
    v.type = T::Number;
    v.n = static_cast<double>(n);
    v.s = std::to_string(n);
    return v;
}
V vbool(bool b) {
    V v;
    v.type = T::Bool;
    v.b = b;
    return v;
}
V vlist(const std::vector<std::string>& xs) {
    V v;
    v.type = T::Array;
    for (const auto& x : xs) v.items.push_back(vstr(x));
    return v;
}
V vobj() {
    V v;
    v.type = T::Object;
    return v;
}
void put(V& o, const char* key, V v) { o.members.emplace_back(key, std::move(v)); }

bool is_model(const std::string& m) {
    return m == "purchase" || m == "maintenance" || m == "subscription" || m == "trial" || m == "free";
}

// Ein optionaler Zeitpunkt
struct When {
    bool set = false;
    long long t = 0;
};
When when(const V& o, const char* key) {
    When w;
    w.set = parse_utc(claim(o, key), w.t);
    return w;
}

struct Access {
    std::string access;
    bool hasReason = false;
    std::string reason;
    When until;
    bool updates = false;
    bool support = false;
};
Access make(const char* access, const char* reason, When until, bool updates, bool support) {
    Access a;
    a.access = access;
    a.hasReason = reason != nullptr;
    if (reason) a.reason = reason;
    a.until = until;
    a.updates = updates;
    a.support = support;
    return a;
}

std::string reason_problem(const char* slot, const V& c, const std::string* activation) {
    if (activation && (!claim_is_string(c, "activation_id") || claim_string(c, "activation_id") != *activation))
        return "activation";
    long long x;
    if (!claim_int(c, "iat", x) || !claim_int(c, "state_seq", x)) return "claims";
    const std::string slotName = slot;
    if (slotName == "lease") {
        const std::string access = claim_string(c, "access");
        const bool ok = claim_int(c, "exp", x) && claim_is_string(c, "license_model") && is_model(claim_string(c, "license_model")) &&
                        claim_is_string(c, "access") && (access == "full" || access == "read_only" || access == "none");
        return ok ? "" : "claims";
    }
    if (slotName == "grant") {
        const bool ok = claim_is_string(c, "license_model") && is_model(claim_string(c, "license_model")) &&
                        (claim_null(c, "max_eligible_release_seq") || claim_int(c, "max_eligible_release_seq", x));
        return ok ? "" : "claims";
    }
    return claim_is_string(c, "reason") && !claim_string(c, "reason").empty() ? "" : "claims";
}

long long int_or(const V& o, const char* key, long long fallback) {
    long long v;
    return claim_int(o, key, v) ? v : fallback;
}

// a neuer als b: höhere state_seq, bei gleicher späteres oder gleiches iat
bool newer(const V& a, const V& b) {
    const long long sa = int_or(a, "state_seq", 0), sb = int_or(b, "state_seq", 0);
    return sa > sb || (sa == sb && int_or(a, "iat", 0) >= int_or(b, "iat", 0));
}

Access after_end(const V& l, long long now, const char* endReason, When end) {
    const When ro = when(l, "read_only_until");
    if (!ro.set) return make("read_only", "read_only", When{}, false, false);
    if (end.set && ro.t > end.t && now <= ro.t) return make("read_only", "read_only", ro, false, false);
    return make("none", endReason, When{}, false, false);
}

Access lease_access(const V& l, long long now) {
    if (claim_string(l, "access") == "none")
        return make("none", claim_is_string(l, "reason") ? claim_string(l, "reason").c_str() : "entitlement_unavailable", When{},
                    false, false);
    const When paid = when(l, "paid_until");
    When grace = when(l, "grace_until");
    if (!grace.set) grace = paid;
    const std::string model = claim_string(l, "license_model");
    if (model == "purchase" || model == "free") {
        const When until = when(l, "access_until");
        if (until.set && now > until.t) return make("none", "expired", When{}, false, false);
        const When uu = when(l, "updates_until"), su = when(l, "support_until");
        const V* ua = claim(l, "updates_allowed");
        const V* sa = claim(l, "support_allowed");
        const bool updates = ua && ua->is(T::Bool) && ua->b && (!uu.set || now <= uu.t);
        const bool support = !su.set ? (sa && sa->is(T::Bool) && sa->b) : now <= su.t;
        return make("full", nullptr, until, updates, support);
    }
    if (model == "maintenance") {
        const bool updates = grace.set && now <= grace.t;
        return make("full", updates && paid.set && now > paid.t ? "grace" : nullptr, When{}, updates, updates);
    }
    if (model == "subscription") {
        if (paid.set && now <= paid.t) return make("full", nullptr, paid, true, true);
        if (grace.set && now <= grace.t) return make("full", "grace", grace, true, true);
        return after_end(l, now, "expired", grace);
    }
    if (model == "trial") {
        const When end = when(l, "trial_until");
        if (end.set && now <= end.t) return make("full", "trial", end, true, true);
        return after_end(l, now, "trial_ended", end);
    }
    return make("none", "entitlement_unavailable", When{}, false, false);
}

// Elemente einer JSON-Liste bzw. die Werte eines Objekts (wie PHP foreach über ein Array)
std::vector<const V*> elements(const V* v) {
    std::vector<const V*> out;
    if (!v) return out;
    if (v->is(T::Array))
        for (const auto& i : v->items) out.push_back(&i);
    else if (v->is(T::Object))
        for (const auto& m : v->members) out.push_back(&m.second);
    return out;
}

std::string text_of(const V* v) {
    if (!v) return {};
    if (v->is(T::String) || v->is(T::Number)) return v->s;
    if (v->is(T::Bool)) return v->b ? "1" : "";
    return {};
}

std::vector<std::string> lease_addons(const V& lease, long long now) {
    std::vector<std::string> out;
    for (const V* a : elements(claim(lease, "addons"))) {
        if (!a->is(T::Object)) continue;
        const When until = when(*a, "access_until");
        if (claim_string(*a, "access") == "full" && (!until.set || now <= until.t)) out.push_back(text_of(claim(*a, "addon_key")));
    }
    return out;
}

struct Base {
    V members = vobj();
};

V base_of(const V* lease, const V* grant, const std::map<std::string, V>& valid) {
    const V* src = lease ? lease : grant;
    V out = vobj();
    put(out, "model", src && claim_is_string(*src, "license_model") ? vstr(claim_string(*src, "license_model")) : V());
    put(out, "plan", lease && claim_is_string(*lease, "plan_key") ? vstr(claim_string(*lease, "plan_key")) : V());
    V features = vobj();
    const V* f = src ? claim(*src, "features") : nullptr;
    if (f && f->is(T::Object)) {
        std::map<std::string, V> sorted;  // letzter doppelter Schlüssel gilt, sortiert wie ksort
        for (const auto& m : f->members) sorted[m.first] = m.second;
        for (auto& m : sorted) features.members.emplace_back(m.first, m.second);
    }
    put(out, "edition", claim_is_string(features, "edition") ? vstr(claim_string(features, "edition")) : V());
    long long n;
    put(out, "seats", src && claim_int(*src, "seats", n) ? vint(n) : V());
    put(out, "features", features);
    put(out, "licensee", lease && claim_is_string(*lease, "licensee") ? vstr(claim_string(*lease, "licensee")) : V());
    put(out, "updatesUntil", lease && claim_is_string(*lease, "updates_until") ? vstr(claim_string(*lease, "updates_until")) : V());
    put(out, "leaseUntil", lease && claim_int(*lease, "exp", n) ? vstr(format_utc(n)) : V());
    put(out, "offlineDays", lease && claim_int(*lease, "offline_days", n) ? vint(n) : V());
    bool any = false;
    long long maxSeq = 0;
    for (const auto& kv : valid) {
        const long long s = int_or(kv.second, "state_seq", 0);
        maxSeq = any ? std::max(maxSeq, s) : s;
        any = true;
    }
    put(out, "stateSeq", any ? vint(maxSeq) : V());
    return out;
}

V result(const V& base, const std::string& access, const char* reason, const std::string& reasonText, When until, bool updates,
         bool support, const V* ceiling, std::vector<std::string> addons, std::vector<std::string> warnings) {
    const bool none = access == "none";
    std::sort(addons.begin(), addons.end());
    addons.erase(std::unique(addons.begin(), addons.end()), addons.end());
    std::sort(warnings.begin(), warnings.end());
    V out = vobj();
    put(out, "access", vstr(access));
    put(out, "run", vbool(!none));
    put(out, "write", vbool(access == "full"));
    put(out, "updates", vbool(!none && updates));
    put(out, "support", vbool(!none && support));
    put(out, "reason", reason ? vstr(reasonText.empty() ? std::string(reason) : reasonText) : V());
    put(out, "accessUntil", until.set ? vstr(format_utc(until.t)) : V());
    long long c;
    put(out, "maxReleaseSeq", value_int(ceiling, c) ? vint(c) : V());
    put(out, "addons", vlist(addons));
    put(out, "warnings", vlist(warnings));
    for (const auto& m : base.members) out.members.push_back(m);
    return out;
}

V result_access(const V& base, const Access& a, const V* ceiling, std::vector<std::string> addons, std::vector<std::string> warnings) {
    return result(base, a.access, a.hasReason ? "x" : nullptr, a.reason, a.until, a.updates, a.support, ceiling, std::move(addons),
                  std::move(warnings));
}

std::string trim_slash(std::string s) {
    while (!s.empty() && s.back() == '/') s.pop_back();
    return s;
}

}  // namespace

V evaluate(const V& store, const KeySet& keys, const VerifyInput& in) {
    long long version = 0;
    const V* proofs = claim(store, "proofs");
    const std::string installation = claim_string(store, "installationId");
    if (!claim_int(store, "v", version) || version != 1 || !claim_is_string(store, "product") ||
        claim_string(store, "product") != in.product || !claim_is_string(store, "issuer") ||
        trim_slash(claim_string(store, "issuer")) != trim_slash(in.issuer) || installation.empty() ||
        !proofs || !(proofs->is(T::Object) || proofs->is(T::Array)))
        throw Error(err::LicenseStoreInvalid, "Lizenzspeicher unbrauchbar (Version, Produkt, Aussteller oder Installation)");
    const bool hasActivation = claim_is_string(store, "activationId");
    const std::string activation = claim_string(store, "activationId");

    // 1. Nachweise prüfen
    std::vector<std::string> warnings;
    std::map<std::string, V> valid;
    bool present = false;
    static const std::pair<const char*, const char*> slots[] = {
        {"lease", "service_lease"}, {"grant", "version_grant"}, {"revocation", "revocation_notice"}};
    for (const auto& [slot, kind] : slots) {
        const V* jws = proofs->is(T::Object) ? claim(*proofs, slot) : nullptr;
        if (!jws || jws->is(T::Null) || (jws->is(T::String) && jws->s.empty())) continue;
        present = true;
        if (!jws->is(T::String)) {
            warnings.push_back(std::string("proof_invalid:") + slot + ":format");
            continue;
        }
        Expect e;
        e.issuer = in.issuer;
        e.product = in.product;
        e.kind = kind;
        e.installationId = installation;
        e.hostHash = in.hostHash;
        ProofCheck r = verify_proof(keys, jws->s, e);
        const std::string problem = r.ok ? reason_problem(slot, r.claims, hasActivation ? &activation : nullptr) : r.reason;
        if (!problem.empty()) {
            warnings.push_back(std::string("proof_invalid:") + slot + ":" + problem);
            continue;
        }
        valid.emplace(slot, std::move(r.claims));
    }
    const V* lease = valid.count("lease") ? &valid.at("lease") : nullptr;
    const V* grant = valid.count("grant") ? &valid.at("grant") : nullptr;
    const V* revocation = valid.count("revocation") ? &valid.at("revocation") : nullptr;

    // 2. Zeituntergrenze
    long long floor = std::max(in.clockFloor, 0LL);
    if (!valid.empty()) {
        floor = in.clockFloor;
        for (const auto& kv : valid) floor = std::max(floor, int_or(kv.second, "iat", 0));
    }
    floor -= kClockTolerance;
    const bool clockOk = in.now >= floor;
    if (!clockOk) warnings.push_back("clock_behind");

    const V base = base_of(lease, grant, valid);

    // 3. Widerruf
    const V* reference = !lease ? grant : (!grant ? lease : (newer(*lease, *grant) ? lease : grant));
    if (revocation && (!reference || newer(*revocation, *reference)))
        return result(base, "none", "x", claim_string(*revocation, "reason"), When{}, false, false, nullptr, {}, warnings);

    // 4. Lease gültig
    long long exp = 0;
    const bool leaseOk = lease && clockOk && claim_int(*lease, "exp", exp) && in.now < exp;
    if (lease && clockOk && !leaseOk) warnings.push_back("lease_expired");
    if (leaseOk) {
        const Access a = lease_access(*lease, in.now);
        const V* ceiling = claim(*lease, "max_release_seq");
        if (ceiling && ceiling->is(T::Null)) ceiling = nullptr;
        if (!a.updates && !ceiling && grant) {
            ceiling = claim(*grant, "max_eligible_release_seq");
            if (ceiling && ceiling->is(T::Null)) ceiling = nullptr;
        }
        long long c = 0;
        if (ceiling && !value_int(ceiling, c)) c = ceiling->integer(0);
        if (a.access != "none" && ceiling && in.releaseSeq > c)
            return result(base, "none", "version_not_covered", "", When{}, false, false, ceiling, {}, warnings);
        return result_access(base, a, ceiling, a.access == "none" ? std::vector<std::string>{} : lease_addons(*lease, in.now), warnings);
    }

    // 5. Versionsnachweis
    if (grant) {
        const V* ceiling = claim(*grant, "max_eligible_release_seq");
        if (ceiling && ceiling->is(T::Null)) ceiling = nullptr;
        long long c = 0;
        if (ceiling && !value_int(ceiling, c)) c = ceiling->integer(0);
        if (ceiling && in.releaseSeq > c)
            return result(base, "none", "version_not_covered", "", When{}, false, false, ceiling, {}, warnings);
        std::vector<std::string> addons;
        for (const V* a : elements(claim(*grant, "addons"))) addons.push_back(a->is(T::Object) ? text_of(claim(*a, "addon_key")) : "");
        return result(base, "full", "offline", "", When{}, false, false, ceiling, addons, warnings);
    }

    // 6. Miete und Test ohne gültigen Lease
    if (lease) {
        const std::string model = claim_string(*lease, "license_model");
        if ((model == "subscription" || model == "trial") && claim_string(*lease, "access") != "none") {
            const When end = when(*lease, model == "trial" ? "trial_until" : "grace_until");
            const When ro = when(*lease, "read_only_until");
            if (!ro.set || (end.set && ro.t > end.t && in.now <= ro.t))
                return result(base, "read_only", "lease_expired", "", ro, false, false, nullptr, {}, warnings);
        }
    }
    const char* reason = lease ? "lease_expired" : (present ? "proof_invalid" : "not_activated");
    return result(base, "none", reason, "", When{}, false, false, nullptr, {}, warnings);
}

}  // namespace gfm::license
