#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

struct GameTime;
class Burials;
class HealthSystem;
class JobSystem;
class MeleeSystem;
class MoodSystem;
class Rooms;
class StateHasher;
class Things;

// Social life (task C20). See docs/design/social.md.
//
// Colonists talk. Every pawn that has someone in earshot starts an interaction now and then (chitchat,
// deep talk, kind words, a slight or an insult, a romantic gesture, a proposal, a breakup); each one
// changes how the other pawn thinks of it (an *opinion*, a number from -100 to 100 kept as memories
// that fade), may leave a mood thought, and gives the talker Social experience. Friends and rivals are
// worked out from opinions; lovers and spouses (and their exes) are bonds that are stored. Partners who
// share a bed now and then have lovin (abstract: they lie in bed together a while; adults only), which
// lifts mood and opinion. No pregnancy. An insult can start a fight with fists that ends
// when someone is hurt.
//
// Unreal does not include this header: it reads the snapshot's `partner` and `socialFight`, the
// `Interaction`, `BondChanged` and `SocialFight` events, and the opinions through `Sim::social()`.

// Concubine: a companionship two free adults both chose, that either may end at any time (docs/design/concubines.md).
// It asks for no faithfulness and leaves no "ex" behind. Both hold the bond: the woman is the other's concubine.
enum class BondKind : uint8_t { Lover, Spouse, ExLover, ExSpouse, Concubine };
inline constexpr int kBondKinds = 5;

COLONY_API const char* bondKindName(BondKind kind);

// What one pawn thinks of another because of something that happened (a chat, a slight...). The
// owner of the component holds it; `other` is the pawn it is about.
struct OpinionMemory {
    Entity other = kNoEntity;
    std::string label;     // "chitchat", "insulted me"
    float offset = 0.0f;
    int64_t expires = 0;   // game second it fades
};

// A bond that is stored (friends and rivals are not: they follow from opinions). Held by both pawns.
struct Bond {
    BondKind kind = BondKind::Lover;
    Entity other = kNoEntity;
    int64_t since = 0;
};

// On every colonist once it first steps (made with its Mood). Every field is saved.
struct Social {
    std::vector<OpinionMemory> memories;
    std::vector<Bond> bonds;
    int64_t nextTalk = 0;      // game second from which it may start an interaction (a pause after any)
    int64_t nextLovin = 0;     // game second from which it may have lovin again (docs/design/lovin.md)
    bool mourned = false;      // dead, and the ones who cared have been told (once)
    // Libido (sneed 2026-12-04, docs/design/lovin.md "Libido"): 0 to 1, fills in `libidoDays`; lovin and self-lovin
    // lower it. Social section 4.
    float libido = 0.5f;
    int64_t lastLovin = -1;     // game second its last lovin with anyone ended (-1: never)
    int64_t lastManLovin = -1;  // a woman's: the last one with a man (harem jealousy)
    int64_t nextAsk = 0;        // game second from which it may ask, or be asked, to be a concubine again. Social section 5.
};

// On a colonist the player suggested should ask `other` to be concubine and partner (docs/design/concubines.md): it
// walks over and asks, and the other answers for itself. Given up at `until`. Social section 5.
struct ConcubineAsk {
    Entity other = kNoEntity;
    int64_t until = 0;
    int64_t nextMove = 0;  // game second to walk towards the other again
};

// On both partners while one walks over to kiss the other (docs/design/lovin.md "Kisses"): the other waits where it
// stands; once they are close the two kiss (the Talking component shows the Kiss interaction). Social section 4.
struct KissDate {
    Entity other = kNoEntity;
    int64_t until = 0;      // game second it gives up (walking) or the kiss ends (kissing)
    bool kissing = false;
    bool walker = false;    // this one walks to the other
};

// On both pawns of the last interaction while it shows (AN1, docs/design/social.md "On screen"): what was said, to
// or by whom, and the game second it stops showing. Unreal plays the talking face and gestures from it. Saved.
struct Talking {
    DefId def;                  // the Interactions def
    Entity with = kNoEntity;    // the other one
    int64_t until = 0;          // game second it stops showing
    bool started = false;       // this pawn spoke (the initiator)
    bool ok = true;             // it worked (a romance or proposal accepted)
};

// On both pawns of a fight that started from an insult: they fight with their fists, one job-free
// pawn against the other, until someone is hurt enough, down, or time runs out. Every field is saved.
struct SocialFight {
    Entity opponent = kNoEntity;
    int64_t startedAt = 0;
    int64_t endsBy = 0;
    int64_t nextMove = 0;      // game second to walk towards the opponent again
};

// On both partners while they have lovin (docs/design/lovin.md): abstract and off-screen in all but name, the two
// simply lie in their shared bed until `until`. Adults only. Every field is saved.
// `pose` is how Unreal lays them under the covers (LovinPose); it is cosmetic.
// `Alone`: self-lovin, a single pawn alone under its covers (partner kNoEntity).
enum class LovinPose : uint8_t { SideBySide, Spooning, Embracing, Alone };
COLONY_API const char* lovinPoseName(LovinPose pose);
struct Lovin {
    Entity partner = kNoEntity;
    int64_t startedAt = 0;
    int64_t until = 0;
    LovinPose pose = LovinPose::SideBySide;
};

// A line of the reasons for an opinion, for the colonist panel.
struct OpinionLine {
    std::string label;
    float offset = 0.0f;
};

// Who a pawn may fall in love with (ours): Straight likes the other gender, Gay the same, Bisexual either, Asexual nobody.
enum class Orientation : uint8_t { Straight, Gay, Bisexual, Asexual };

// An interaction def (Interactions) as the system reads it.
struct SocialInteraction {
    DefId def;
    std::string defName;
    float weight = 1.0f;
    std::string opinionLabel;      // what the recipient's opinion memory is called, empty for none
    float opinionOffset = 0.0f;
    float opinionDays = 0.0f;
    int stackLimit = 0;            // 0: SocialRules' stackLimit
    float xp = 0.0f;
    float showSeconds = 0.0f;      // how long it shows on the two, game seconds; 0: SocialRules' talkShowSeconds
    std::string initiatorTrigger;  // mood thought triggers, empty for none
    std::string recipientTrigger;
    bool hasMinOpinion = false;
    float minOpinion = 0.0f;
    bool hasMaxOpinion = false;
    float maxOpinion = 0.0f;
    std::string bond;              // "Lover", "Spouse", "ExLover", "Concubine" or empty
    bool endsConcubine = false;    // `ends` is "Concubine": the two are concubine and partner no more
    float successBase = 1.0f;
    bool requiresAdult = false;
    bool requiresSingleOrOpen = false;
    bool requiresLover = false;
    bool requiresPartner = false;  // a lover, spouse or concubine
    bool requiresConcubine = false;
    bool massage = false;          // the asker gives the other a shoulder or back massage (JobSystem::startMassage)
    std::string rejectedTrigger;
    std::string acceptedTrigger;
};

// The numbers from SocialRules (data/defs/Rules) and the interactions.
struct COLONY_API SocialRules {
    bool present = false;
    float friendOpinion = 20.0f;
    float rivalOpinion = -20.0f;
    float meanHours = 6.0f;              // between one pawn's talks, when somebody is in earshot
    float maxDistance = 6.0f;            // metres
    float opinionMin = -100.0f;
    float opinionMax = 100.0f;
    float defaultXp = 15.0f;             // Social experience when an interaction def has none
    // Ours.
    float minGapMinutes = 20.0f;         // after taking part in an interaction a pawn starts none for this long
    float talkShowSeconds = 120.0f;      // how long an interaction shows on the two pawns (Talking), game seconds (ours)
    float tableChatMeanMinutes = 15.0f;  // between talks of a pawn playing or chatting beside another
    float compatibilityMax = 10.0f;      // two strangers' opinion of each other lies within +-this, from a hash of the pair
    int stackLimit = 3;                  // opinion memories of one kind a pawn holds about one other
    float kindWordsMoodBelow = 40.0f;    // kind words go to someone whose mood is under this
    float romanceOpinionScale = 100.0f;  // success chance = base * (1 + the target's opinion / this)
    int adultAge = 18;
    float fightChance = 0.1f;            // an insult starts a fight this often (twice for a Brawler)
    float fightPain = 0.25f;             // the fight ends when either has this much pain
    float fightBloodLoss = 0.1f;         // ...or this much blood loss
    float fightMaxMinutes = 5.0f;        // ...or after this long
    float fightWalkEvery = 2.0f;         // seconds between steps towards the opponent
    std::string fightLabel = "got in a fight with me";
    // Bonds: how a stored bond moves the opinion (the Bonds defs), and the mood thought's trigger when the
    // other pawn dies (the strongest of these only).
    float bondOpinion[kBondKinds] = {40.0f, 60.0f, -25.0f, -25.0f, 20.0f};  // by BondKind
    std::string spouseDeath, loverDeath, concubineDeath, friendDeath, rivalDeath;
    // Social skill (ours): each level adds this share to what a good chat gives and to the odds of romance.
    float skillOpinionPerLevel = 0.05f;
    float skillRomancePerLevel = 0.02f;
    // Cheating and jealousy (ours): a pawn with a lover or spouse whom it thinks less of than `cheatPartnerBelow`
    // makes romance attempts on others at `cheatWeightFactor` times the usual weight.
    float cheatWeightFactor = 0.15f;
    float cheatPartnerBelow = 60.0f;
    std::string cheatedLabel = "cheated on me", tookPartnerLabel = "took my partner";
    float cheatedOffset = -40.0f, cheatedDays = 60.0f, tookPartnerOffset = -20.0f, tookPartnerDays = 60.0f;
    float jealousFightChance = 0.25f;    // the betrayed one fights the new lover (not a Wimp or a Kind one)
    std::string cheatedThought;          // mood thought triggers; empty for none
    std::string weddingGuestThought, weddingPartyThought;
    // The wedding party (ours): colonists within `partyMaxDistance` metres walk to the couple and stay `partyMinutes`,
    // each gaining `partyJoyPerHour` of recreation.
    float partyMinutes = 60.0f;
    float partyJoyPerHour = 0.4f;
    float partyMaxDistance = 80.0f;
    // Orientation (ours), a share of pawns each, by Orientation; pawns without a gender (no Colonist record) like anybody.
    float orientationWeights[4] = {0.7f, 0.1f, 0.15f, 0.05f};
    // Seeing a loved one or a friend die (ours): whoever stands within this many metres in the same room, or both out in the open,
    // gets this thought on top of the loss.
    float witnessRadius = 12.0f;
    std::string witnessThought;
    // Lovin (docs/design/lovin.md). Partners lying in the same bed, the later of them down for at most `lovinWindowMinutes`
    // (the first is still awake), both adults and both past their `nextLovin`, have lovin for `lovinMinutes` (a share of
    // an hour, RimWorld's 0.1 to 1.1 hours, recalled). Afterwards each gets the mood thought and the opinion memory about
    // the other, and waits a while by its age before the next (RimWorld's interval curve, recalled, with a spread).
    std::string lovinThought;            // mood thought trigger; empty for none
    std::string lovinLabel = "lovin'";
    float lovinOpinion = 10.0f;
    float lovinOpinionDays = 1.0f;
    float lovinWindowMinutes = 30.0f;
    float lovinMinMinutes = 6.0f;
    float lovinMaxMinutes = 66.0f;
    std::vector<std::pair<float, float>> lovinIntervalHours{{16.0f, 1.5f}, {22.0f, 1.5f}, {30.0f, 4.0f}, {50.0f, 12.0f}, {75.0f, 36.0f}};
    float lovinIntervalSpread = 0.3f;    // hours, the standard deviation around the curve
    float lovinIntervalMin = 0.5f;       // hours
    // Crashlanded's relationships (sneed 2026-12-04, docs/design/lovin.md "Harems"), `harems` true: men love women only,
    // women love men and, less often, women (more so when women outnumber men); a man may have many women (a harem) without
    // it being cheating, a woman one man (and any women). Orientation weights are then unused.
    bool harems = false;
    float womanForWomanWeight = 0.25f;   // a woman's romance weight towards a woman, times the women-to-men ratio (1 to 4)
    float haremWeightFactor = 0.5f;      // romance weight of a pawn that already has a partner and may add one
    float haremShare = 0.5f;             // a harem woman's relationship mood and opinion gains are this share
    std::string lovinHaremThought, marriedHaremThought, weddingPartyHaremThought;
    // Concubines (docs/design/concubines.md): free adults only, both choose, either may leave. The asker and the one asked
    // each need `concubineMinLibido` and the interaction's minOpinion; then the one asked says yes with the interaction's
    // successBase, moved by its opinion, its attraction and its libido. Each night each of the two says yes or no anew.
    bool concubines = false;
    std::string concubineInteraction = "AskConcubine";
    float concubineMinLibido = 0.2f;
    float concubinePartneredWeight = 0.25f;  // the weight of an ask, for each of the two who already has a partner
    float concubineRetryDays = 1.0f;         // neither asks or is asked again for this long after a no
    float concubineWalkMinutes = 60.0f;      // how long a suggested ask may take to reach the other
    float concubineRewalkSeconds = 30.0f;    // it turns towards the other again this often
    float concubineLovinMinLibido = 0.2f;
    float concubineLovinMinOpinion = 0.0f;
    float concubineLovinYes = 0.8f;          // the chance each says yes on a night it could
    float concubineRecharge = 1.0f;          // a concubine's libido comes back this many times faster
    float concubineReserve = 1.0f;           // and holds this many times as much; her bar shows the share of it left
    // Libido: fills from 0 to 1 in `libidoDays`; lovin drops it by the drops, self-lovin by `selfLovinDrop`. A pawn at 0
    // never has lovin; lovin starts when both are above 0 and one of them wants it (above its threshold).
    float libidoDays = 3.0f;
    float libidoStart = 0.5f;
    float libidoDropWoman = 0.4f, libidoDropMan = 0.4f, libidoDropHarem = 0.2f;
    float libidoWantsWoman = 0.4f, libidoWantsMan = 0.0f, libidoWantsHaremMan = 0.2f;
    float libidoWilling = 0.01f;         // under this (0% on the bar) a pawn has no lovin at all
    float selfLovinAbove = 0.5f;
    float selfLovinSeconds = 1350.0f;    // game seconds: sneed's 45 real seconds at 1x
    float selfLovinDrop = 0.4f;
    // Kisses (an Interactions def, `kissInteraction`): the asker walks over (at most `kissWalkSeconds`), they stand
    // `kissGap` metres apart and kiss for `kissSeconds`.
    std::string kissInteraction = "Kiss";
    float kissWalkSeconds = 600.0f;      // game seconds (20 real seconds at 1x)
    float kissSeconds = 120.0f;          // 4 real seconds at 1x
    float kissGap = 0.5f;
    float fightOffset = -20.0f;          // each one's opinion of the other afterwards...
    float fightDays = 30.0f;             // ...for this long
    std::vector<SocialInteraction> interactions;

    static SocialRules read(const DefDatabase& defs);
    const SocialInteraction* find(const std::string& defName) const;
    // How long an interaction (its def) shows on the two, game seconds.
    float showSeconds(DefId interaction) const;
};

// Keeps opinions, bonds, interactions and fights. One `step` per game second.
class COLONY_API SocialSystem {
public:
    SocialSystem(Things& things, Rooms& rooms, HealthSystem& health, MeleeSystem& melee, MoodSystem& mood,
                 JobSystem& jobs, const DefDatabase& defs, const GameTime& time, uint64_t seed);

    const SocialRules& rules() const { return rules_; }
    SocialRules& rules() { return rules_; }  // tests turn rules off or on

    // What `pawn` thinks of `other`, -100 to 100: compatibility, traits, bonds and memories. 0 for
    // pawns that take no part in social life.
    float opinion(Entity pawn, Entity other) const;
    // The same, with the reasons.
    std::vector<OpinionLine> opinionLines(Entity pawn, Entity other) const;
    // Friends: both think at least friendOpinion of each other. A rival: `pawn` thinks at most
    // rivalOpinion of `other`.
    bool friends(Entity a, Entity b) const;
    bool rival(Entity pawn, Entity other) const;
    // The stored bond between two pawns, or null.
    const Bond* bondBetween(Entity a, Entity b) const;
    // The pawn's spouse, else its lover, else its concubine (or whose concubine it is), else none.
    Entity partner(Entity pawn) const;
    // Every lover, spouse and concubine, lowest id first.
    std::vector<Entity> partners(Entity pawn) const;
    // Lovers, spouses, or concubine and partner.
    bool mates(Entity a, Entity b) const;
    // Whether anything romantic (a romance attempt, a proposal, a kiss, a shared bed, lovin) may happen between the two: both
    // of adult age, and both free, or both slaves, or both prisoners in the same room. Bonds from before stay on record.
    bool romanceAllowed(Entity a, Entity b) const;
    // Harems (SocialRules.harems): a man with two women or more, or one of his women. `haremMan` is a woman's man, or
    // the man himself.
    bool inHarem(Entity pawn) const;
    Entity haremMan(Entity pawn) const;
    // Whom the pawn shares a bed with tonight: its partner; in a harem the man takes his women in turn, one a night
    // (the others sleep in their own beds, or with a woman partner). kNoEntity: nobody.
    Entity bedmateTonight(Entity pawn) const;
    // Swaps the harem's beds for tonight's turn (JobSystem calls it before a pawn finds its bed): tonight's woman takes
    // the place in the man's bed of the one who had it, who takes hers.
    void rotateHaremBeds(Entity pawn);
    // A harem woman whose man has had lovin with another since she last had it with him (the jealousy thought).
    bool haremJealous(Entity pawn) const;
    // 0 to 1, or -1 for a pawn without one (no social life, no Colonist record or under adult age).
    float libido(Entity pawn) const;
    // A free adult woman who holds the concubine role or is somebody's concubine (sneed 2026-12-24): more libido.
    bool isConcubine(Entity pawn) const;
    bool sexuallyFrustrated(Entity pawn) const;
    // Whether the pawn is in a kiss now (walking over or kissing).
    bool kissing(Entity pawn) const;
    // Concubines (docs/design/concubines.md). Whether the two are concubine and partner.
    bool concubines(Entity a, Entity b) const;
    // Why `asker` can't ask `other` now, in plain words for the player; empty: it can, and wants to. The other's own mind
    // is not told here: it answers when it is asked.
    std::string concubineReason(Entity asker, Entity other) const;
    // The chance `decider` says yes to `other`: 0 when it doesn't want to.
    float concubineChance(Entity decider, Entity other) const;
    // The player's suggestion that `asker` asks `other`: it walks over and asks. False, with the reason, if it can't or won't.
    bool suggestConcubine(Entity asker, Entity other, std::string& error);
    // Ends it at once, with no hard feelings on either side. False if they are no such pair.
    bool endConcubine(Entity a, Entity b, std::string& error);
    // A living person of the colony who is nobody's slave or prisoner, with no order for its arrest.
    bool freePerson(Entity pawn) const;
    // ... with a known age of 18 or over (never less, whatever the data says).
    bool freeAdult(Entity pawn) const;
    // Neither can hold the other's freedom over them: both free, or both slaves; never a prisoner. What couples need.
    bool equalStanding(Entity a, Entity b) const;
    // On its feet, in no mental break and not drunk or drugged.
    bool soundMind(Entity pawn) const;
    // Another system's reason for `pawn` to think better or worse of `other` for some days.
    void remember(Entity pawn, Entity other, const std::string& label, float offset, float days) { addMemory(pawn, other, label, offset, days, 0); }
    bool fighting(Entity pawn) const;
    // Whether the pawn is having lovin now (docs/design/lovin.md).
    bool inLovin(Entity pawn) const;
    // The hours `pawn` waits after lovin before the next, before the spread: RimWorld's curve over its age.
    float lovinIntervalHours(Entity pawn) const;
    // The interaction showing on the pawn now (null when none: never had one, or its time is over).
    const Talking* talking(Entity pawn) const;
    // The pawn's orientation: from a hash of the pawn and the world seed, so it never changes and needs no saving.
    Orientation orientationOf(Entity pawn) const;
    // Whether `pawn` could fall in love with `other` (their genders against `pawn`'s orientation). One-sided; a romance
    // needs it both ways.
    bool attractedTo(Entity pawn, Entity other) const;

    // Starts `interaction` (an Interactions defName) from `initiator` to `recipient` now, as the dev
    // command and tests do. The opinion limits are ignored; what the interaction requires (a lover,
    // adults) and whether the two can talk (alive, awake, not downed, fighting or under the player's
    // hand, within earshot) are not. `outcome` 1 makes a roll succeed, 0 fail, -1 leaves it to the dice.
    bool interact(Entity initiator, Entity recipient, const std::string& interaction, int outcome, std::string& error);

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Told who missed somebody who has just died, before their marriage ends (Burials.h).
    void setBurials(Burials* burials) { burials_ = burials; }
    // How much more often somebody who is looking for a mate asks a man (Newcomers.h); 1 for everybody else.
    void setSeeker(std::function<float(Entity)> seeker) { seeker_ = std::move(seeker); }
    // Asked when two agree to marry: true when they will wait for their wedding (Gatherings.h), false to marry them on the spot.
    // `promised`: those two are waiting for theirs, so nobody asks again.
    void setWedding(std::function<bool(Entity, Entity)> waits, std::function<bool(Entity, Entity)> promised) {
        weddingWaits_ = std::move(waits);
        promised_ = std::move(promised);
    }
    // At the end of the vows: they are married, with the thoughts that brings. No party is made for them.
    void marry(Entity a, Entity b);
    void part(Entity a, Entity b);  // it is off: they are each other's ex
    // `pawn` thinks this much more of `other` for a while.
    void remember(Entity pawn, Entity other, const std::string& label, float offset, float days, int stackLimit) { addMemory(pawn, other, label, offset, days, stackLimit); }

    // One game second, after the job system and before the mood system: makes the components, tells
    // the ones who cared about a death, ends fights, walks the fighters, and rolls the talks.
    void step(int64_t now);

    // Hashes one thing's social components (Sim::stateHash calls it for every thing).
    void hashThing(Entity e, StateHasher& h) const;

    // Counters for tests and simrun.
    struct Stats {
        uint64_t talks = 0;       // interactions of every kind
        uint64_t chitchats = 0;
        uint64_t deepTalks = 0;
        uint64_t kindWords = 0;
        uint64_t slights = 0;
        uint64_t insults = 0;
        uint64_t romances = 0;    // attempts
        uint64_t lovers = 0;      // bonds formed
        uint64_t proposals = 0;
        uint64_t weddings = 0;
        uint64_t breakups = 0;
        uint64_t fights = 0;
        uint64_t cheats = 0;          // romances begun by somebody who already had a partner
        uint64_t weddingGuests = 0;   // thoughts of a wedding party given to the others
        uint64_t partyGuests = 0;     // colonists sent to a wedding party spot (the couple too)
        uint64_t lovins = 0;          // lovin finished (one per couple)
        uint64_t selfLovins = 0;      // self-lovin finished
        uint64_t kisses = 0;          // kisses that happened
        uint64_t concubineAsks = 0;
        uint64_t concubines = 0;      // asks that were answered with yes
        uint64_t concubineEnds = 0;
    };
    const Stats& stats() const { return stats_; }
    Stats& stats() { return stats_; }

private:
    struct Candidate {
        Entity other = kNoEntity;
        size_t interaction = 0;
        float weight = 0.0f;
    };

    bool takesPart(Entity pawn) const;
    bool canTalk(Entity pawn) const;
    bool inEarshot(Entity a, Entity b, float radius = -1.0f);
    float compatibility(Entity a, Entity b) const;
    float traitOpinion(Entity of) const;
    float traitWeight(Entity pawn, const std::string& interaction) const;
    bool hasTrait(Entity pawn, const char* trait) const;
    bool isAdult(Entity pawn) const;
    bool single(Entity pawn) const;
    bool eligible(Entity initiator, Entity recipient, const SocialInteraction& interaction, bool checkOpinion) const;
    void addMemory(Entity pawn, Entity other, const std::string& label, float offset, float days, int stackLimit);
    void setBond(Entity a, Entity b, BondKind kind);
    void dropBond(Entity a, Entity b, BondKind kind);
    void perform(Entity initiator, Entity recipient, const SocialInteraction& interaction, int outcome);
    void thought(Entity pawn, const std::string& trigger);
    void learn(Entity pawn, double xp);
    void jealousy(Entity betrayed, Entity cheater, Entity newLover);
    void weddingParty(Entity a, Entity b);
    void gatherParty(Entity a, Entity b, const std::vector<Entity>& pawns);
    float skillFactor(Entity pawn, float perLevel) const;
    void startFight(Entity a, Entity b);
    void endFight(Entity a, Entity b, const char* why);
    void stepFights();
    void stepLovin(int64_t now, const std::vector<Entity>& pawns);
    void stepLibido(const std::vector<Entity>& pawns);
    void stepKisses(int64_t now, const std::vector<Entity>& pawns);
    void startKiss(Entity initiator, Entity recipient, const SocialInteraction& interaction);
    void endKiss(Entity a, Entity b);
    bool female(Entity pawn) const;
    bool male(Entity pawn) const;
    Entity bedmateByTurn(Entity pawn) const;
    Entity maleMate(Entity woman) const;
    Entity promisedMan(Entity woman) const;  // her lover or husband: being a concubine promises nothing
    bool committed(Entity pawn) const;       // has a lover or spouse
    bool hasBond(Entity a, Entity b, BondKind kind) const;
    int64_t nightNow() const;
    const char* concubineBar(Entity asker, Entity other) const;
    bool concubineWilling(Entity pawn, Entity other) const;
    bool concubineTonight(Entity pawn, Entity other) const;
    void dropConcubine(Entity a, Entity b);
    void stepConcubines(int64_t now, const std::vector<Entity>& pawns);
    int femaleMates(Entity man) const;
    bool cheats(Entity initiator, Entity recipient) const;
    bool recipientFree(Entity initiator, Entity recipient) const;
    bool lovinWanted(Entity pawn) const;
    float lovinDrop(Entity pawn) const;
    void countGenders(const std::vector<Entity>& pawns);
    bool lovinReady(Entity pawn, int64_t now) const;
    Entity lovinBed(Entity pawn, int64_t& layDownAt) const;
    void endLovin(Entity a, Entity b, bool done);
    void mourn(Entity dead);
    void roll(Entity pawn, const std::vector<Entity>& pawns);
    double unit(Entity pawn, uint64_t salt) const;
    void push(EventType type, Entity a, Entity b, const std::string& message, int count, float amount);

    Things& things_;
    Rooms& rooms_;
    HealthSystem& health_;
    MeleeSystem& melee_;
    MoodSystem& mood_;
    JobSystem& jobs_;
    const DefDatabase& defs_;
    const GameTime& time_;
    uint64_t seed_;
    SocialRules rules_;
    Stats stats_;
    std::vector<Event>* events_ = nullptr;
    Burials* burials_ = nullptr;
    std::function<bool(Entity, Entity)> weddingWaits_;
    std::function<float(Entity)> seeker_;
    std::function<bool(Entity, Entity)> promised_;
    std::vector<DefId> highs_;               // the hediffs of being drunk or drugged
    std::vector<Candidate> candidates_;      // scratch
    std::vector<Entity> near_;               // scratch
    int adultWomen_ = 0;                     // this step's colonists of age, for women's romance weights
    int adultMen_ = 0;
};

}  // namespace colony
