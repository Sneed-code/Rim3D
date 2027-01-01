#include "ColonySim/ClothMotion.h"

#include "ColonySim/ClothVec.h"

#include <algorithm>
#include <cmath>

namespace colony::cloth {

namespace {

constexpr float kMotionTwoPi = 6.2831853f;
constexpr float kMotionEase = 0.7f;      // seconds a near piece takes to go live or back
constexpr float kMotionStep = 1.0f / 60.0f;

float motionFrac(float x) { return x - std::floor(x); }

float motionSmooth(float lo, float hi, float x) {
    const float t = std::clamp((x - lo) / (hi - lo), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// What tells one piece from its neighbour: where it is in the film. The shader works out the same.
float motionPhase(const Piece& piece) {
    return motionFrac(piece.pivot.x * 0.3719f + piece.pivot.y * 0.2347f + piece.pivot.z * 0.1931f + piece.seed);
}

Vec motionSample(const Motion& m, int hang, int level, int frame, float u, float v) {
    const float x = std::clamp(u, 0.0f, 1.0f) * static_cast<float>(m.shape.cols - 1);
    const float y = std::clamp(v, 0.0f, 1.0f) * static_cast<float>(m.shape.rows - 1);
    const int i = std::min(static_cast<int>(x), m.shape.cols - 2), j = std::min(static_cast<int>(y), m.shape.rows - 2);
    const float fx = x - static_cast<float>(i), fy = y - static_cast<float>(j);
    return mix(mix(m.at(hang, level, frame, i, j), m.at(hang, level, frame, i + 1, j), fx),
               mix(m.at(hang, level, frame, i, j + 1), m.at(hang, level, frame, i + 1, j + 1), fx), fy);
}

// The wind across the piece (its own y) and along it, as a direction.
void motionTurn(const Piece& piece, const WeatherNow& weather, float& along, float& into) {
    const float c = std::cos(piece.yaw), s = std::sin(piece.yaw);
    along = weather.dirX * c + weather.dirY * s;
    into = -weather.dirX * s + weather.dirY * c;
}

}  // namespace

Vec filmWind(const Hang& hang, float strength) {
    const float speed = strength * kWindMetres;
    if (hang.swivel) {
        return {speed, 0.0f, 0.0f};
    }
    // Along a wall the wind slides past and lifts it off; anything free takes it nearly square, never quite.
    const float turn = hang.wall >= 0.0f ? 1.72f : 0.35f;
    return {speed * std::sin(turn), speed * std::cos(turn), hang.lie == Lie::Out ? 0.12f * speed : 0.0f};
}

Motion makeMotion(const Rules& rules, const MotionShape& shape, int only) {
    Motion out;
    out.shape = shape;
    out.hangs = static_cast<int>(rules.hangs.size());
    out.film.assign(static_cast<size_t>(out.width()) * static_cast<size_t>(out.height()), {});
    const int levels = static_cast<int>(shape.strengths.size());
    const size_t count = static_cast<size_t>(shape.cols) * static_cast<size_t>(shape.rows);
    for (int hang = 0; hang < out.hangs; ++hang) {
        const Hang& spec = rules.hangs[static_cast<size_t>(hang)];
        const Fabric* fabric = rules.fabric(spec.fabric);
        if (!fabric || (only >= 0 && only != hang)) {
            continue;
        }
        for (int level = 0; level < levels; ++level) {
            Sheet sheet;
            sheet.hang(spec, *fabric, shape.cols, shape.rows, 7U + static_cast<uint32_t>(hang));
            Wind wind;
            wind.velocity = filmWind(spec, shape.strengths[static_cast<size_t>(level)]);
            wind.period = shape.period;
            wind.seed = 11U + static_cast<uint32_t>(hang) * 7U;
            const float step = shape.period / static_cast<float>(shape.frames);
            const int parts = std::max(1, static_cast<int>(std::ceil(step / kMotionStep - 0.01f)));
            const float part = step / static_cast<float>(parts);
            const int substeps = std::max(8, static_cast<int>(std::ceil(part / 0.0009f)));
            const auto go = [&](int frame, const Wind& air) {
                for (int n = 0; n < parts; ++n) {
                    sheet.step(part, static_cast<float>(frame) * step + static_cast<float>(n) * part, air, {}, 0.0f, substeps);
                }
            };
            // It hangs and falls into its folds first, then three rounds of the film pass before it is kept; the last part of
            // one round is eased into the end of the round before, so that it comes back to where it began.
            const int settle = static_cast<int>(4.0f / step);
            Wind calm = wind;
            calm.velocity = wind.velocity * 0.05f;
            for (int k = 0; k < settle; ++k) {
                go(k, calm);
            }
            if (spec.tie != 0.0f) {
                sheet.tie(spec.tie);
            }
            std::vector<std::vector<Vec>> kept;
            const int blend = shape.frames / 4;
            const int run = 3 * shape.frames;
            for (int k = 0; k < run; ++k) {
                if (k >= run - shape.frames - blend) {
                    kept.push_back(sheet.points());
                }
                go(k, wind);
            }
            const std::vector<Vec>& flat = sheet.flat();
            std::vector<Vec> middle(count);
            for (int f = 0; f < shape.frames; ++f) {
                // kept[blend + f] is frame f; the last `blend` frames ease towards kept[0 ..], the run up to frame 0.
                const int before = f - (shape.frames - blend);
                const float t = before >= 0 ? motionSmooth(0.0f, 1.0f, static_cast<float>(before + 1) / static_cast<float>(blend + 1)) : 0.0f;
                for (size_t n = 0; n < count; ++n) {
                    Vec p = kept[static_cast<size_t>(blend + f)][n];
                    if (before >= 0) {
                        p = mix(p, kept[static_cast<size_t>(before)][n], t);
                    }
                    const Vec off = p - flat[n];
                    const int i = static_cast<int>(n) % shape.cols, j = static_cast<int>(n) / shape.cols;
                    const size_t row = static_cast<size_t>((hang * levels + level) * shape.rows + j);
                    out.film[row * static_cast<size_t>(out.width()) + static_cast<size_t>(f * shape.cols + i)] = off;
                    middle[n] = middle[n] + off * (1.0f / static_cast<float>(shape.frames));
                }
            }
            for (size_t n = 0; n < count; ++n) {
                const int i = static_cast<int>(n) % shape.cols, j = static_cast<int>(n) / shape.cols;
                const size_t row = static_cast<size_t>((hang * levels + level) * shape.rows + j);
                out.film[row * static_cast<size_t>(out.width()) + static_cast<size_t>(shape.frames * shape.cols + i)] = middle[n];
            }
        }
    }
    return out;
}

float gustAt(const WeatherNow& w, float x, float y) {
    // As UWindSubsystem's WindGust and the plants' FolWindCode.
    const float along = (x * w.dirX + y * w.dirY) * w.gustWave;
    const float across = (-x * w.dirY + y * w.dirX) * w.gustWave * 0.37f;
    const float wave = std::clamp(0.5f + 0.5f * std::sin(along - w.gustPhase + 0.8f * std::sin(across)), 0.0f, 1.0f);
    return wave * wave * wave;
}

float pushOn(const Rules& rules, const Piece& piece, const WeatherNow& weather) {
    const Hang& hang = rules.hangs[static_cast<size_t>(piece.hang)];
    const Fabric* fabric = rules.fabric(hang.fabric);
    float along = 0.0f, into = 0.0f;
    motionTurn(piece, weather, along, into);
    const float edge = hang.swivel ? 1.0f : 0.5f + 0.5f * std::fabs(into);
    const float heavy = 1.0f / std::sqrt(1.0f + (fabric ? fabric->soak : 0.0f) * std::clamp(weather.wet, 0.0f, 1.0f));
    return weather.strength * piece.open * (1.0f + weather.gustShare * gustAt(weather, piece.pivot.x, piece.pivot.y)) * edge * heavy;
}

Vec pose(const Rules& rules, const Motion& motion, const Piece& piece, const WeatherNow& weather, float u, float v) {
    const Hang& hang = rules.hangs[static_cast<size_t>(piece.hang)];
    const std::vector<float>& strong = motion.shape.strengths;
    const float push = pushOn(rules, piece, weather);
    // Which two strengths it is between; below the first it only sways less, to nothing in still air.
    const float swing = std::clamp(push / strong[0], 0.0f, 1.0f);
    int level = 0;
    while (level + 2 < static_cast<int>(strong.size()) && push > strong[static_cast<size_t>(level + 1)]) {
        ++level;
    }
    const float t = std::clamp((push - strong[static_cast<size_t>(level)]) / (strong[static_cast<size_t>(level + 1)] - strong[static_cast<size_t>(level)]), 0.0f, 1.0f);
    const float time = motionFrac(weather.clock / motion.shape.period + motionPhase(piece)) * static_cast<float>(motion.shape.frames);
    const int f0 = std::min(static_cast<int>(time), motion.shape.frames - 1);
    const int f1 = (f0 + 1) % motion.shape.frames;
    const float tf = time - static_cast<float>(f0);
    const int middle = motion.shape.frames;
    const auto mean = [&](int l) { return motionSample(motion, piece.hang, l, middle, u, v); };
    const auto now = [&](int l) { return mix(motionSample(motion, piece.hang, l, f0, u, v), motionSample(motion, piece.hang, l, f1, u, v), tf); };
    const Vec lean = mix(mean(level), mean(level + 1), t);
    const Vec all = mix(now(level), now(level + 1), t);
    const Vec still = mean(0);

    float along = 0.0f, into = 0.0f;
    motionTurn(piece, weather, along, into);
    Vec off;
    if (hang.swivel) {
        off = lean + (all - lean) * swing;
        // Turned about the edge it is held by, to fly downwind.
        const float turn = std::atan2(into, along) * motionSmooth(0.02f, 0.3f, push);
        const float c = std::cos(turn), s = std::sin(turn);
        const float x = u * hang.width + off.x;
        const float y = off.y;
        off.x = x * c - y * s - u * hang.width;
        off.y = x * s + y * c;
    } else {
        // It leans the way the wind takes it; against a wall or a frame it can't go back far.
        const float side = hang.mirror ? std::clamp(into * 2.0f, -1.0f, 1.0f) : 0.35f + 0.65f * std::clamp(into, 0.0f, 1.0f);
        const Vec bent = lean - still;
        off = still + Vec{bent.x, bent.y * side, bent.z} + (all - lean) * swing;
    }
    return {off.x * piece.width / hang.width, off.y * piece.height / hang.height, off.z * piece.height / hang.height};
}

Vec restOf(const Rules& rules, const Motion& motion, const Piece& piece, float u, float v) {
    const Hang& hang = rules.hangs[static_cast<size_t>(piece.hang)];
    const Vec off = motionSample(motion, piece.hang, 0, motion.shape.frames, u, v);
    return {off.x * piece.width / hang.width, off.y * piece.height / hang.height, off.z * piece.height / hang.height};
}

void Live::start(const Rules& rules, const Motion& motion, int slots) {
    rules_ = &rules;
    motion_ = &motion;
    slots_.clear();
    slots_.resize(static_cast<size_t>(std::max(slots, 0)));
}

void Live::clear() {
    for (Slot& slot : slots_) {
        slot = {};
    }
}

void Live::enter(Slot& slot, const Want& want, const WeatherNow& weather) {
    const MotionShape& shape = motion_->shape;
    slot.key = want.key;
    slot.piece = want.piece;
    slot.share = 0.0f;
    Hang hang = rules_->hangs[static_cast<size_t>(want.piece.hang)];
    const float real = want.piece.scale;
    const float up = want.piece.height * real / hang.height;
    hang.width = want.piece.width * real;
    hang.height = want.piece.height * real;
    hang.drop *= up;
    hang.sag *= up;
    hang.wall = hang.wall >= 0.0f ? hang.wall * up : hang.wall;
    const float across = want.piece.width * real / rules_->hangs[static_cast<size_t>(want.piece.hang)].width;
    for (Vec& of : hang.boxes) {
        of = {of.x * across, of.y * up, of.z * up};
    }
    for (Hold& hold : hang.holds) {
        hold.every *= hold.side == Side::Left || hold.side == Side::Right ? up : across;
    }
    const Fabric* fabric = rules_->fabric(hang.fabric);
    slot.sheet.hang(hang, fabric ? *fabric : Fabric{}, shape.cols, shape.rows, 7U + static_cast<uint32_t>(want.piece.hang));
    // From what the film shows now, moving as it moves.
    const size_t count = static_cast<size_t>(shape.cols) * static_cast<size_t>(shape.rows);
    std::vector<Vec> at(count), speed(count);
    WeatherNow soon = weather;
    soon.clock += 0.05f;
    for (int j = 0; j < shape.rows; ++j) {
        for (int i = 0; i < shape.cols; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(shape.cols - 1), v = static_cast<float>(j) / static_cast<float>(shape.rows - 1);
            const size_t n = static_cast<size_t>(j * shape.cols + i);
            const Vec now = pose(*rules_, *motion_, want.piece, weather, u, v);
            const Vec then = pose(*rules_, *motion_, want.piece, soon, u, v);
            at[n] = slot.sheet.flat()[n] + now * real;
            speed[n] = (then - now) * (real / 0.05f);
        }
    }
    slot.sheet.place(at, speed);
    if (hang.tie != 0.0f) {
        slot.sheet.tie(hang.tie * up);
    }
    slot.off.assign(count, {});
}

void Live::update(const std::vector<Want>& wants, const std::vector<Capsule>& bodies, const WeatherNow& weather, float seconds, int substeps, const Spread& spread,
                  const Stir& stir) {
    if (!rules_ || !motion_ || slots_.empty()) {
        return;
    }
    for (Slot& slot : slots_) {
        slot.wanted = false;
    }
    std::vector<const Want*> late;
    const size_t most = std::min(wants.size(), slots_.size());
    for (size_t n = 0; n < most; ++n) {
        const auto has = std::find_if(slots_.begin(), slots_.end(), [&](const Slot& slot) { return slot.key == wants[n].key; });
        if (has != slots_.end()) {
            has->wanted = true;
            has->piece = wants[n].piece;
        } else {
            late.push_back(&wants[n]);
        }
    }
    for (const Want* want : late) {
        const auto free = std::find_if(slots_.begin(), slots_.end(), [](const Slot& slot) { return slot.key == 0; });
        if (free == slots_.end()) {
            break;  // one is easing out; next time
        }
        enter(*free, *want, weather);
        free->wanted = true;
    }
    const float dt = std::clamp(seconds, 0.0f, 0.1f);
    const auto one = [&](int index) {
        Slot& slot = slots_[static_cast<size_t>(index)];
        if (slot.key == 0) {
            return;
        }
        slot.share = std::clamp(slot.share + (slot.wanted ? dt : -dt) / kMotionEase, 0.0f, 1.0f);
        if (!slot.wanted && slot.share <= 0.0f) {
            slot = {};
            return;
        }
        const Piece& piece = slot.piece;
        const float real = piece.scale;
        const float c = std::cos(piece.yaw), s = std::sin(piece.yaw);
        const auto into = [&](const Vec& p) {
            const Vec q = p - piece.origin;
            return Vec{q.x * c + q.y * s, -q.x * s + q.y * c, q.z};
        };
        Shapes shapes;
        for (const Capsule& body : bodies) {
            const Capsule near{into(body.a), into(body.b), body.ra, body.rb};
            const float reach = piece.width * real + piece.height * real + body.ra + body.rb;
            if (dot(near.a, near.a) < reach * reach || dot(near.b, near.b) < reach * reach) {
                shapes.capsules.push_back(near);
            }
        }
        // The film's own eddies, on a clock that runs on; the gust and the wind's turn are the weather's.
        const Hang& hang = rules_->hangs[static_cast<size_t>(piece.hang)];
        Wind wind;
        const float gust = piece.open * (1.0f + weather.gustShare * gustAt(weather, piece.pivot.x, piece.pivot.y));
        const float speed = weather.strength * gust * kWindMetres;
        wind.velocity = {speed * (weather.dirX * c + weather.dirY * s), speed * (-weather.dirX * s + weather.dirY * c),
                         hang.lie == Lie::Out ? 0.12f * speed : 0.0f};
        const Vec blast = weather.blasts.airAt(piece.origin, piece.open);
        wind.velocity = wind.velocity + Vec{blast.x * c + blast.y * s, -blast.x * s + blast.y * c, blast.z};
        wind.period = motion_->shape.period;
        wind.seed = 11U + static_cast<uint32_t>(piece.hang) * 7U;
        const auto turned = [c, s](const Vec& way) { return Vec{way.x * c + way.y * s, -way.x * s + way.y * c, way.z}; };
        const float size = std::max(piece.width, piece.height) * real;
        for (const Gust& own : stir.gusts) {
            Gust gone = own;
            gone.at = into(own.at);
            gone.along = turned(own.along);
            if (length(gone.at) < size + gone.radius) {
                wind.gusts.push_back(gone);
            }
        }
        for (const Blow& blow : stir.blows) {
            slot.sheet.knock(into(blow.at), turned(blow.speed), blow.radius);
        }
        const float clock = motionFrac(weather.clock / motion_->shape.period + motionPhase(piece)) * motion_->shape.period;
        const int steps = std::max(1, static_cast<int>(std::ceil(dt / kMotionStep - 0.01f)));
        for (int k = 0; k < steps; ++k) {
            slot.sheet.step(dt / static_cast<float>(steps), clock + dt * static_cast<float>(k) / static_cast<float>(steps), wind, shapes, weather.wet, substeps);
        }
        const std::vector<Vec>& p = slot.sheet.points();
        const std::vector<Vec>& flat = slot.sheet.flat();
        for (size_t n = 0; n < p.size() && n < slot.off.size(); ++n) {
            slot.off[n] = (p[n] - flat[n]) * (1.0f / real);
        }
    };
    if (spread) {
        spread(static_cast<int>(slots_.size()), one);
    } else {
        for (int n = 0; n < static_cast<int>(slots_.size()); ++n) {
            one(n);
        }
    }
}

}  // namespace colony::cloth
