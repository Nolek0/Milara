#include "milara_ai/decision.h"
#include "milara_ai/json.h"
#include "milara_ai/math.h"
#include <cmath>

namespace mai {

static const char* kActionNames[] = {"Routine", "Idle", "Flee", "Hide", "Cower", "HandsUp", "CallPolice", "Film",
                                     "Investigate", "Watch", "Insult", "Shove", "Fight", "HelpVictim"};
static_assert(sizeof(kActionNames) / sizeof(kActionNames[0]) == size_t(Action::Count), "noms des actions");

static const char* kInputNames[] = {"toujours", "peur", "colere", "curiosite", "stress", "courage", "agressivite",
                                    "trait_curieux", "civisme", "nervosite", "sociabilite", "sante", "menace_proche",
                                    "menace_armee", "vise", "attaque", "bouscule", "provocation", "luca_proche",
                                    "luca_arme", "temoin", "blesse_proche", "evenement", "nuit", "police_proche",
                                    "panique_foule", "attaquant_fort"};
static_assert(sizeof(kInputNames) / sizeof(kInputNames[0]) == size_t(Input::Count), "noms des entrées");

const char* actionName(Action a) { return int(a) < int(Action::Count) ? kActionNames[int(a)] : "?"; }
bool actionFromName(const std::string& s, Action& out) {
    for (int i = 0; i < int(Action::Count); ++i)
        if (s == kActionNames[i]) { out = Action(i); return true; }
    return false;
}
const char* inputName(Input i) { return int(i) < int(Input::Count) ? kInputNames[int(i)] : "?"; }

float Consideration::evaluate(float x) const {
    x = saturate(x);
    float y;
    switch (curve) {
        case Curve::Linear: y = a * x + b; break;
        case Curve::Inverse: y = a * (1.f - x) + b; break;
        case Curve::Quadratic: y = std::pow(x, a) + b; break;
        case Curve::Logistic: y = 1.f / (1.f + std::exp(-a * (x - c))) + b; break;
        case Curve::Step: y = x >= c ? a : b; break;
        default: y = x;
    }
    return saturate(y);
}

float scoreAction(const ActionDef& def, const float* inputs, float* detail) {
    if (def.weight <= 0 || def.considerations.empty()) return 0.f;
    float score = 1.f;
    for (size_t k = 0; k < def.considerations.size(); ++k) {
        float v = def.considerations[k].evaluate(inputs[int(def.considerations[k].input)]);
        if (detail) detail[k] = v;
        score *= v;
        if (score <= 0.f) break;
    }
    // Compensation : plus il y a de considérations, plus le produit baisse ; on corrige.
    float n = float(def.considerations.size());
    float mod = 1.f - 1.f / n;
    score += (1.f - score) * mod * score;
    return score * def.weight;
}

static Curve curveFromName(const std::string& s) {
    if (s == "inverse") return Curve::Inverse;
    if (s == "quadratique") return Curve::Quadratic;
    if (s == "logistique") return Curve::Logistic;
    if (s == "seuil") return Curve::Step;
    return Curve::Linear;
}

bool loadDecisionSettings(const Json& j, DecisionSettings& out, std::string* warnings) {
    if (!j.isObject()) return false;
    out.inertia = j.getF("inertie", out.inertia);
    out.urgentRatio = j.getF("urgence", out.urgentRatio);
    const Json& acts = j["actions"];
    for (size_t i = 0; i < acts.size(); ++i) {
        Action a;
        if (!actionFromName(acts.keyAt(i), a)) {
            if (warnings) *warnings += "action inconnue : " + acts.keyAt(i) + "\n";
            continue;
        }
        const Json& d = acts[i];
        ActionDef def;
        def.weight = d.getF("poids", 0.f);
        def.minDuration = d.getF("duree_min", 1.f);
        def.cooldown = d.getF("recharge", 0.f);
        const Json& cs = d["considerations"];
        for (size_t k = 0; k < cs.size(); ++k) {
            Consideration c;
            std::string in = cs[k].getS("entree", "toujours");
            bool found = false;
            for (int t = 0; t < int(Input::Count); ++t)
                if (in == kInputNames[t]) { c.input = Input(t); found = true; }
            if (!found && warnings) *warnings += "entree inconnue : " + in + "\n";
            c.curve = curveFromName(cs[k].getS("courbe", "lineaire"));
            c.a = cs[k].getF("a", c.curve == Curve::Logistic ? 10.f : 1.f);
            c.b = cs[k].getF("b", 0.f);
            c.c = cs[k].getF("c", 0.5f);
            def.considerations.push_back(c);
        }
        out.actions[int(a)] = def;
    }
    return true;
}

void DecisionSettings::setDefaults() {
    // Valeurs de secours si decisions.json manque : vie normale et fuite seulement.
    for (auto& a : actions) a = ActionDef();
    ActionDef& r = actions[int(Action::Routine)];
    r.weight = 0.5f;
    r.considerations.push_back({Input::Fear, Curve::Inverse, 1.f, 0.f, 0.5f});
    ActionDef& f = actions[int(Action::Flee)];
    f.weight = 1.f;
    f.minDuration = 4.f;
    f.considerations.push_back({Input::Fear, Curve::Logistic, 12.f, 0.f, 0.5f});
}

} // namespace mai
