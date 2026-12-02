#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <deque>

using namespace geode::prelude;

namespace {
    constexpr int JUMP_BUTTON = 1;

    struct BufferedJump {
        bool player1;
        int ticksLeft;
        bool released;
        bool releaseNextTick = false;
    };
}

class $modify(AdaptiveInputBufferLayer, GJBaseGameLayer) {
    struct Fields {
        std::deque<BufferedJump> queuedJumps;
        bool replaying = false;
        int lastAttempts = -1;
    };

    bool isBufferActive() const {
        if (!Mod::get()->getSettingValue<bool>("enabled")) {
            return false;
        }

        auto const threshold = Mod::get()->getSettingValue<int64_t>("activation-attempts");
        return m_attempts >= threshold;
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        auto* fields = m_fields.self();

        if (fields->replaying || button != JUMP_BUTTON || !isBufferActive()) {
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
            return;
        }

        auto* player = isPlayer1 ? m_player1 : m_player2;
        if (!player || player->m_isDart || player->m_isOnGround) {
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
            return;
        }

        auto pending = fields->queuedJumps.end();
        for (auto it = fields->queuedJumps.begin(); it != fields->queuedJumps.end(); ++it) {
            if (it->player1 == isPlayer1) {
                pending = it;
                break;
            }
        }

        if (!down && pending != fields->queuedJumps.end()) {
            pending->released = true;
            return;
        }

        if (down) {
            if (pending == fields->queuedJumps.end()) {
                auto frames = Mod::get()->getSettingValue<int64_t>("buffer-frames");
                fields->queuedJumps.push_back({
                    isPlayer1,
                    static_cast<int>(frames * 4),
                    false,
                    false
                });
            }
            return;
        }

        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        auto* fields = m_fields.self();

        // Clear stale input when a new attempt starts.
        if (fields->lastAttempts != m_attempts) {
            fields->queuedJumps.clear();
            fields->lastAttempts = m_attempts;
        }

        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);

        if (!isBufferActive()) {
            fields->queuedJumps.clear();
            return;
        }

        // GD can split a physics tick into two calls. Only advance the
        // buffer once on the non-half call.
        if (isHalfTick) {
            return;
        }

        for (auto it = fields->queuedJumps.begin(); it != fields->queuedJumps.end();) {
            auto* player = it->player1 ? m_player1 : m_player2;

            if (!player) {
                it = fields->queuedJumps.erase(it);
                continue;
            }

            // A tap released before landing must be released on the next
            // physics tick, not in the same tick as the replayed press.
            if (it->releaseNextTick) {
                fields->replaying = true;
                GJBaseGameLayer::handleButton(false, JUMP_BUTTON, it->player1);
                fields->replaying = false;
                it = fields->queuedJumps.erase(it);
                continue;
            }

            if (player->m_isOnGround && !player->m_isDart) {
                fields->replaying = true;
                GJBaseGameLayer::handleButton(true, JUMP_BUTTON, it->player1);
                fields->replaying = false;

                if (it->released) {
                    it->releaseNextTick = true;
                    ++it;
                } else {
                    it = fields->queuedJumps.erase(it);
                }
                continue;
            }

            if (--it->ticksLeft <= 0) {
                it = fields->queuedJumps.erase(it);
            } else {
                ++it;
            }
        }
    }
};

$on_mod(Loaded) {
    log::info("Adaptive Input Buffer loaded");
}
