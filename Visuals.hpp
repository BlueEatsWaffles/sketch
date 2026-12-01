#pragma once
#include <Geode/Geode.hpp>
#include <vector>

namespace visuals {

void onLevelEnter();
void onReset(PlayLayer* pl);
void postUpdate(PlayLayer* pl, float dt);
void afterTick(GJBaseGameLayer* g);   // every physics tick (hit border path)
void percent(PlayLayer* pl);

bool isDebugNode(cocos2d::CCDrawNode* node);
bool isOverlayNode(cocos2d::CCDrawNode* node);            // hit borders, hitboxes, markers
void overlayNodes(std::vector<cocos2d::CCNode*>& out);    // those nodes, while in a level
void addDeathMarker(PlayLayer* pl, PlayerObject* p);
void addClickMarker(PlayLayer* pl, bool p1);
void clearDeathMarkers();
cocos2d::ccColor4F recolor(cocos2d::ccColor4F const& original);

int borderShapes();     // hit border shapes found on screen last frame
bool bordersBackup();   // true = found them with the backup search

}  // namespace visuals
