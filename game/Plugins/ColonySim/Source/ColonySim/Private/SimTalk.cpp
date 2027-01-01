// Talk scenes, the sim's part (docs/design/scenes.md "Talks"): where everybody stands for one.

#include "ColonySim/Combat.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Glide.h"
#include "ColonySim/Health.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/TalkScene.h"
#include "ColonySim/TalkSight.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Water.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {
constexpr float kTalkReachM = 12.0f;       // further off nobody is fetched for a talk
constexpr float kTalkEnemiesM = 60.0f;     // as startScene
constexpr float kTalkStepsASecond = 30.0f;  // at the speed a scene is walked in
}  // namespace

const TalkStaging& Sim::talkStaging() const {
    static const TalkStaging kNone;
    return talkStaging_ ? *talkStaging_ : kNone;
}

bool Sim::talkHolds(Entity pawn) const {
    return talkStaging_ && time_.steps < talkStaging_->holdUntil &&
           std::any_of(talkStaging_->people.begin() + 1, talkStaging_->people.end(), [&](const TalkStaging::Person& p) { return p.pawn == pawn; });
}

bool Sim::startTalk(const std::string& scene, const std::vector<Entity>& with, std::string& error) {
    std::vector<Sim*> maps{this};
    for (OtherMap& map : otherMaps_) {
        maps.push_back(map.sim.get());
    }
    for (Sim* map : maps) {
        for (const auto [pawn, person, pos] : map->things_->registry().view<const Colonist, const Position>().each()) {
            (void)pos;
            if (!person.protagonist) {
                continue;
            }
            Event told;
            if (!map->startTalkHere(scene, pawn, with, told, error)) {
                return false;
            }
            events_.push_back(std::move(told));
            return true;
        }
    }
    error = "you are on the road: wait until you have arrived";
    return false;
}

bool Sim::startTalkHere(const std::string& scene, Entity player, std::vector<Entity> with, Event& told, std::string& error, bool evenAlone) {
    const Def* def = defs_->find("Scenes", scene);
    if (def == nullptr || !hasTalk(*def)) {
        error = "there is no talk '" + scene + "'";
        return false;
    }
    entt::registry& reg = things_->registry();
    if (health_->incapacitated(player) || reg.any_of<Traverse, Gliding, Levitating>(player)) {
        error = "you are in no state for it";
        return false;
    }
    // `enemiesM`: a talk in the middle of a fight, with a door between; what goes on upstairs doesn't count for it.
    if (enemyNear(player, static_cast<float>(def->number("talk.enemiesM", kTalkEnemiesM)), def->has("talk.enemiesM"))) {
        error = "not with enemies this close";
        return false;
    }
    const TalkScript script = readTalk(*def);
    const Position home = reg.get<Position>(player);
    const auto metresOff = [&](Entity e) {
        const Position& p = reg.get<Position>(e);
        const float dx = p.x - home.x;
        const float dy = p.y - home.y;
        return std::sqrt(dx * dx + dy * dy);
    };
    // Whoever wasn't named is the nearest person about who isn't an enemy.
    while (with.size() + 1 < script.people.size()) {
        Entity nearest = kNoEntity;
        float least = kTalkReachM;
        for (const auto [other, mover, pos] : reg.view<const Mover, const Position>().each()) {
            (void)mover;
            if (other == player || pos.level != home.level || !reg.all_of<PawnLooks>(other) || health_->incapacitated(other) ||
                std::find(with.begin(), with.end(), other) != with.end()) {
                continue;
            }
            const FactionId side = fighters_->factionOf(other);
            if (side != kPlayerFaction && !fighters_->alliedWithPlayer(side) && !reg.any_of<Visitor, Prisoner>(other)) {
                continue;
            }
            if (const float far = metresOff(other); far < least || (far == least && other < nearest)) {
                least = far;
                nearest = other;
            }
        }
        if (nearest == kNoEntity && evenAlone) {
            break;  // their lines are only heard: a quest never waits for somebody who may not exist
        }
        if (nearest == kNoEntity) {
            error = "there is nobody here to talk to";
            return false;
        }
        with.push_back(nearest);
    }
    with.resize(std::min(with.size(), script.people.empty() ? size_t{0} : script.people.size() - 1));
    std::vector<Entity> people{player};
    for (const Entity other : with) {
        if (!things_->exists(other) || !reg.all_of<Position, Mover>(other) || other == player) {
            error = "they aren't here";
            return false;
        }
        if (health_->incapacitated(other)) {
            error = "they are in no state for it";
            return false;
        }
        if (reg.get<Position>(other).level != home.level || metresOff(other) > kTalkReachM) {
            error = "go closer first";
            return false;
        }
        people.push_back(other);
    }

    // The stage lies with the map, its middle at the other one's feet (or the player's own).
    const Position& centre = reg.get<Position>(people.size() > 1 ? people[1] : player);
    StageFrame frame;
    frame.x = centre.x;
    frame.y = centre.y;
    frame.level = centre.level;
    frame.z = map_.heightAt(centre.x, centre.y, centre.level);
    std::vector<TalkBody> bodies;
    for (size_t i = 0; i < people.size(); ++i) {
        bodies.push_back(talkBodyOf(*this, people[i], frame, i < script.people.size() ? script.people[i] : std::string()));
        bodies.back().fixed = bodies.back().fixed || reg.any_of<Rider>(people[i]) || (i > 0 && reg.all_of<PlayerControl>(people[i]));
    }
    for (TalkBody& other : talkBystanders(*this, frame, people)) {
        bodies.push_back(std::move(other));
    }
    const CellPos from = cellOf(home);
    const TalkStand stand = [&](FilmVec& at, float radius) {
        const FilmVec spot = frame.toMap(at);
        const CellPos c{static_cast<int>(std::floor(spot.x)), static_cast<int>(std::floor(spot.y)), frame.level};
        if (!map_.inBounds(c) || !map_.walkable(c) || !map_.regions().canWalk(from, c)) {
            return false;
        }
        const float wide = std::clamp(radius, kPawnRadius, 0.6f);
        if (!pawnFitsAt(map_, spot.x, spot.y, wide, frame.level) || map_.solids().hits(spot.x, spot.y, wide * 0.9f, frame.level) ||
            waterContactAt(map_, spot.x, spot.y, frame.level).swimming()) {
            return false;
        }
        at.z = map_.heightAt(spot.x, spot.y, frame.level) - frame.z;
        return true;
    };
    TalkScript played = script;
    played.enter = script.enter && reg.all_of<PlayerControl>(player) && !reg.any_of<Rider>(player);  // nobody else can be walked in
    const TalkMapSight sight(*this, frame);
    const TalkStaged staged = stageTalk(readFilm(*def), played, bodies, sight, stand, readTalkRules(*defs_));
    if (staged.ok) {
        bodies = staged.bodies;
    }

    talkStaging_ = std::make_shared<TalkStaging>();
    TalkStaging& out = *talkStaging_;
    out.scene = scene;
    out.level = frame.level;
    out.unsure = staged.unsure;
    out.holdUntil = time_.steps + 60;  // the picture takes a moment to go dark before the game stops for it
    for (size_t i = 0; i < people.size(); ++i) {
        const TalkBody& b = bodies[i];
        FilmVec spot = frame.toMap(b.feet);
        if (i == 0) {
            out.markX = spot.x;
            out.markY = spot.y;
            if (staged.ok && staged.walk) {
                out.walk = true;
                spot = frame.toMap(staged.from);
                const float dx = spot.x - out.markX;
                const float dy = spot.y - out.markY;
                out.holdUntil = time_.steps + static_cast<int64_t>((std::sqrt(dx * dx + dy * dy) / 1.0f + 2.0f) * kTalkStepsASecond);
            }
        }
        const FilmVec ahead = frame.toMap(FilmVec{b.toX, b.toY, 0.0f});
        const float toX = ahead.x - frame.x;
        const float toY = ahead.y - frame.y;
        out.people.push_back(TalkStaging::Person{b.key, people[i], toX, toY});
        if (!staged.ok || b.fixed) {
            continue;
        }
        Position& pos = reg.get<Position>(people[i]);
        pos.x = spot.x;
        pos.y = spot.y;
        Mover& mover = reg.get<Mover>(people[i]);
        mover.path.clear();
        mover.next = 0;
        mover.vx = 0.0f;
        mover.vy = 0.0f;
        mover.fromX = pos.x;
        mover.fromY = pos.y;
        mover.blockedSteps = 0;
        mover.heldSteps = 0;
        mover.ghostSteps = 0;
        mover.stuckSteps = 0;
        mover.phaseSteps = 0;
        if (Posture* posture = reg.try_get<Posture>(people[i])) {
            posture->stance = Stance::Standing;
            posture->facingX = toX;
            posture->facingY = toY;
        }
    }
    told.type = EventType::StoryScene;
    told.thing = player;
    told.target = people.size() > 1 ? people[1] : kNoEntity;
    told.cell = cellOf(reg.get<Position>(player));
    told.def = defs_->idOf("Scenes", scene);
    told.message = scene;
    told.x = out.markX;
    told.y = out.markY;
    return true;
}

}  // namespace colony
