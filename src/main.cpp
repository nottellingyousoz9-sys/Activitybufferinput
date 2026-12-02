#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/utils/cocos.hpp>
#include <deque>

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
