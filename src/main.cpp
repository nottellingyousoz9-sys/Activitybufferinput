#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/utils/cocos.hpp>
#include <deque>
#include <algorithm>
#include <vector>

using namespace geode::prelude;

namespace {
    constexpr int JUMP_BUTTON = 1;

    struct DelayedInput {
        bool player1;
        bool down;
        int ticksLeft;
    };

    // Global so the toggle survives the PlayLayer being recreated by restart.
    bool g_macroEnabled = false;
    CCNode* findRestartSpriteRecursive(CCNode* node) {
        if (!node) return nullptr;

        // PauseLayer stores its buttons inside nested menus, so search each
        // subtree rather than only the PauseLayer's immediate children.
        if (auto* found = getChildBySpriteFrameName(node, "GJ_replayBtn_001.png")) {
            return found;
        }

        auto* children = node->getChildren();
        if (!children) return nullptr;

        for (unsigned int i = 0; i < children->count(); ++i) {
            auto* child = dynamic_cast<CCNode*>(children->objectAtIndex(i));
            if (auto* found = findRestartSpriteRecursive(child)) {
                return found;
            }
        }
        return nullptr;
    }

}

class $modify(AdaptiveInputBufferPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto* restartSprite = findRestartSpriteRecursive(this);
        if (!restartSprite) {
            log::warn("Restart sprite not found; macro toggle button skipped");
            return;
        }

        // The restart sprite is nested inside its menu item. Walk upward
        // until we reach the CCMenu so the new item is actually clickable.
        CCNode* restartMenuItem = restartSprite;
        CCNode* menuNode = restartMenuItem->getParent();
        while (menuNode && !typeinfo_cast<CCMenu*>(menuNode)) {
            restartMenuItem = menuNode;
            menuNode = menuNode->getParent();
        }
        auto* menu = typeinfo_cast<CCMenu*>(menuNode);
        if (!menu) {
            log::warn("Could not find the restart button's CCMenu; macro toggle button skipped");
            return;
        }

        auto* playSprite = CCSprite::createWithSpriteFrameName("GJ_playBtn_001.png");
        if (!playSprite) {
            log::warn("Could not create pause-menu play toggle sprite");
            return;
        }

        auto* toggleButton = CCMenuItemSpriteExtra::create(
            playSprite,
            this,
            menu_selector(AdaptiveInputBufferPauseLayer::onToggleMacro)
        );
        if (!toggleButton) {
            log::warn("Could not create pause-menu macro toggle button");
            return;
        }

        toggleButton->setScale(0.55f);
        playSprite->setOpacity(145);
        playSprite->setColor(g_macroEnabled ? ccGREEN : ccGRAY);

        auto restartPosition = restartMenuItem->getPosition();
        toggleButton->setPosition(
            restartPosition.x - restartMenuItem->getContentSize().width * 0.9f,
            restartPosition.y
        );
        toggleButton->setID("adaptive-input-buffer-toggle"_spr);
        menu->addChild(toggleButton, 1000);

        log::info("Adaptive Input Buffer pause-menu toggle added");
    }

    void onToggleMacro(CCObject* sender) {
        g_macroEnabled = !g_macroEnabled;

        if (auto* button = typeinfo_cast<CCMenuItemSpriteExtra*>(sender)) {
            if (auto* sprite = typeinfo_cast<CCSprite*>(button->getNormalImage())) {
                sprite->setColor(g_macroEnabled ? ccGREEN : ccGRAY);
                sprite->setOpacity(145);
            }
        }

        log::info("Adaptive Input Buffer macro toggled {}", g_macroEnabled ? "on" : "off");
    }
};

class $modify(AdaptiveInputBufferLayer, GJBaseGameLayer) {
    struct Fields {
        std::deque<DelayedInput> queuedInputs;
        bool replaying = false;
        int lastAttempts = -1;
        int observerTicks = 0;
    };

    bool isMacroActive() const {
        return Mod::get()->getSettingValue<bool>("enabled") && g_macroEnabled;
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        auto* fields = m_fields.self();

        if (fields->replaying || button != JUMP_BUTTON || !isMacroActive()) {
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
            return;
        }

        // Record the exact Wave input edge while observer-only is active.
        // This is diagnostic only: the original input is passed through below.
        if (Mod::get()->getSettingValue<bool>("observer-only")) {
            auto* player = isPlayer1 ? m_player1 : m_player2;
            if (player && player->m_isDart && !player->m_isDead) {
                auto p = player->m_position;
                log::info(
                    "Wave input: {} player={} pos=({:.2f},{:.2f}) stepY={:.3f} speed={:.3f}",
                    down ? "down" : "up", isPlayer1 ? 1 : 2,
                    p.x, p.y, player->m_diagonalYStep, player->m_playerSpeed
                );
            }
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
            return;
        }

        auto delayFrames = Mod::get()->getSettingValue<int64_t>("delay-frames");
        auto delayTicks = static_cast<int>(delayFrames * 4);

        if (delayTicks <= 0) {
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
            return;
        }

        // Delay presses and releases equally, preserving tap/hold duration.
        // The queue is capped to prevent runaway growth if input is spammed.
        if (fields->queuedInputs.size() < 256) {
            fields->queuedInputs.push_back({isPlayer1, down, delayTicks});
        }
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        auto* fields = m_fields.self();

        if (fields->lastAttempts != m_attempts) {
            fields->queuedInputs.clear();
            fields->lastAttempts = m_attempts;
        }

        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);

        if (isHalfTick) {
            return;
        }

        // Read-only Wave observer: samples positions and nearby object IDs.
        // It does not call collision routines or alter player state.
        if (isMacroActive() && Mod::get()->getSettingValue<bool>("observer-only")) {
            auto* player = m_player1;
            if (player && player->m_isDart && !player->m_isDead) {
                if (++fields->observerTicks >= 4) {
                    fields->observerTicks = 0;
                    auto p = player->m_position;
                    auto prev = player->m_lastPosition;
                    log::info(
                        "Wave sample: pos=({:.2f},{:.2f}) prev=({:.2f},{:.2f}) stepY={:.3f} speed={:.3f}",
                        p.x, p.y, prev.x, prev.y,
                        player->m_diagonalYStep, player->m_playerSpeed
                    );

                    struct NearbyObject {
                        float dx;
                        GameObject* object;
                    };
                    std::vector<NearbyObject> nearby;
                    if (m_collisionBlocks) {
                        for (unsigned int i = 0; i < m_collisionBlocks->count(); ++i) {
                            auto* object = typeinfo_cast<GameObject*>(m_collisionBlocks->objectAtIndex(i));
                            if (!object || object->m_isDisabled) {
                                continue;
                            }
                            auto objectPos = object->getPosition();
                            float dx = objectPos.x - p.x;
                            if (dx >= -24.f && dx <= 220.f &&
                                std::abs(objectPos.y - p.y) <= 180.f) {
                                nearby.push_back({dx, object});
                            }
                        }
                    }
                    std::sort(nearby.begin(), nearby.end(),
                        [](NearbyObject const& a, NearbyObject const& b) {
                            return a.dx < b.dx;
                        });
                    auto count = std::min<size_t>(nearby.size(), 6);
                    for (size_t i = 0; i < count; ++i) {
                        auto* object = nearby[i].object;
                        auto objectPos = object->getPosition();
                        log::info(
                            "Wave nearby: id={} type={} pos=({:.1f},{:.1f}) dx={:.1f}",
                            object->m_objectID, static_cast<int>(object->m_objectType),
                            objectPos.x, objectPos.y, nearby[i].dx
                        );
                    }
                    if (nearby.empty()) {
                        log::info("Wave nearby: no collision-block entries in sample range");
                    }
                }
            }
            fields->queuedInputs.clear();
            return;
        }

        if (!isMacroActive()) {
            fields->queuedInputs.clear();
            return;
        }

        for (auto it = fields->queuedInputs.begin(); it != fields->queuedInputs.end();) {
            if (--it->ticksLeft <= 0) {
                auto event = *it;
                it = fields->queuedInputs.erase(it);

                fields->replaying = true;
                GJBaseGameLayer::handleButton(event.down, JUMP_BUTTON, event.player1);
                fields->replaying = false;
            } else {
                ++it;
            }
        }
    }
};

$on_mod(Loaded) {
    log::info("Adaptive Input Buffer loaded");
}
