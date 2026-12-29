// The fields of the classes that state.cpp writes, from the headers of gothic-api. X(class, its parent) F(field)... E
// Left out: notes that the engine writes again before it reads them, such as the last path search, and counters that only go on.
X(zCVob, None) F(globalVobTreeNode) F(trafoObjToWorld)
  F(bbox3D) F(bsphere3D) F(touchVobList) F(type) F(groundShadowSizePacked) F(homeWorld) F(groundPoly) F(callback_ai) F(trafo) F(visual)
  F(visualAlpha) F(m_fVobFarClipZScale) F(m_AniMode) F(m_aniModeStrength) F(m_zBias) F(rigidBody) F(lightColorStat) F(lightColorDyn)
  F(lightDirectionStat) F(vobPresetName) F(eventManager) F(nextOnTimer) F(showVisual) F(drawBBox3D) F(visualAlphaEnabled) F(physicsEnabled)
  F(staticVob) F(ignoredByTraceRay) F(collDetectionStatic) F(collDetectionDynamic) F(castDynShadow) F(lightColorStatDirty) F(lightColorDynDirty)
  F(isInMovementMode) F(sleepingMode) F(mbInsideEndMovementMethod) F(visualCamAlign) F(collButNoMove)
  F(dontWriteIntoArchive) F(bIsInWater) F(bIsAmbientVob) F(m_poCollisionObjectClass) F(m_poCollisionObject) E
X(oCVob, zCVob) E
X(zCVobLight, zCVob) F(lightData) F(affectedPolyMap) F(lightPresetInUse) E
X(zCVobSound, zCZone) F(soundName) F(soundRadius) F(soundMode) F(soundStartOn) F(soundIsRunning) F(soundIsAmbient3D) F(soundHasObstruction)
  F(soundVolType) F(soundAllowedToRun) F(soundAutoStart) F(soundRandDelay) F(soundRandDelayVar) F(soundVolume) F(soundConeAngle) F(sfx) F(sfxHandle)
  F(soundRandTimer) F(obstruction0) F(obstruction1) F(obstructionFrameTime) E
X(zCVobSoundDaytime, zCVobSound) F(soundStartTime) F(soundEndTime) F(soundName2) F(sfx2) F(activeSection) E
X(zCZone, zCVob) F(world) E
X(zCZoneZFog, zCZone) F(fogRangeCenter) F(innerRangePerc) F(fogColor) F(bFadeOutSky) F(bOverrideColor) E
X(zCZoneReverb, zCZone) F(reverbPresetNr) F(reverbPresetWeight) F(innerRangePerc) E
X(zCZoneMusic, zCZone) E
X(oCZoneMusic, zCZoneMusic) F(enabled) F(local_enabled) F(priority) F(ellipsoid) F(reverbLevel) F(volumeLevel) F(loop) F(dayEntranceDone)
  F(nightEntranceDone) E
X(zCZoneVobFarPlane, zCZone) F(vobFarZ) F(innerRangePerc) E
X(zCTriggerBase, zCVob) F(triggerTarget) E
X(zCTrigger, zCTriggerBase) F(filterFlags.reactToOnTrigger) F(filterFlags.reactToOnTouch) F(filterFlags.reactToOnDamage)
  F(filterFlags.respondToObject) F(filterFlags.respondToPC) F(filterFlags.respondToNPC) F(respondToVobName) F(numCanBeActivated) F(retriggerWaitSec)
  F(damageThreshold) F(fireDelaySec) F(nextTimeTriggerable) F(savedOtherVob) F(countCanBeActivated) E
X(zCMover, zCTrigger) F(keyframeList) F(actKeyPosDelta) F(actKeyframeF) F(actKeyframe) F(nextKeyframe) F(moveSpeedUnit) F(advanceDir) F(moverState)
  F(numTriggerEvents) F(stayOpenTimeDest) F(model) F(sfxMoving) F(moveSpeed) F(stayOpenTimeSec) F(touchBlockerDamage)
  F(moverLocked) F(autoLinkEnabled) F(autoRotate) F(moverAniType) F(moverBehavior) F(touchBehavior) F(posLerpType) F(speedType) F(soundOpenStart)
  F(soundOpenEnd) F(soundMoving) F(soundCloseStart) F(soundCloseEnd) F(soundLock) F(soundUnlock) F(soundUseLocked) E
X(zCTriggerList, zCTrigger) F(triggerTargetList) F(fireDelayList) F(listProcess) F(actTarget) F(sendOnTrigger) E
X(zCTriggerTeleport, zCTrigger) F(teleportSoundName) F(teleportSound) E
X(zCTriggerUntouch, zCTriggerBase) E
X(zCTriggerWorldStart, zCTriggerBase) F(fireOnlyFirstTime) F(hasFired) E
X(zCCodeMaster, zCTriggerBase) F(slaveVobNameList) F(triggerTargetFailure) F(flags.orderRelevant) F(flags.untriggerCancels)
  F(flags.firstFalseIsFailure) F(slaveTriggeredList) F(numSlavesTriggered) E
X(zCMessageFilter, zCTriggerBase) F(sendWhenTriggered) F(sendWhenUntriggered) E
X(zCMoverControler, zCTriggerBase) F(moverMessage) F(gotoFixedKeyframe) E
X(oCTriggerScript, zCTrigger) F(scriptFunc) E
X(oCTriggerChangeLevel, zCTrigger) F(levelName) F(startVob) E
X(oCCSTrigger, zCTrigger) E
X(oCObjectGenerator, zCVob) F(speed) F(objectName) E
X(zCEffect, zCVob) E
X(zCEarthquake, zCEffect) F(radiusSquare) F(timeMSec) F(amplitude) E
X(zCPFXControler, zCEffect) F(pfxName) F(killVobWhenDone) F(pfxStartOn) E
X(zCTouchDamage, zCEffect) F(damage) F(damageType) F(damageRepeatDelaySec) F(damageVolDownScale) F(damageCollType) E
X(zCVobAnimate, zCEffect) F(startOn) F(isRunning) E
X(zCVobLensFlare, zCEffect) F(lensFlareFX) E
X(zCVobScreenFX, zCEffect) F(blend) F(cinema) F(fovMorph) F(fovSaved) F(fovSavedFirst) E
X(zCTouchAnimate, zCEffect) F(touchSoundName) F(touchSound) E
X(zCTouchAnimateSound, zCTouchAnimate) F(touchSoundName) E
X(zCVobSpot, zCVob) F(timerEnd) F(inUseVob) E
X(zCCSCamera, zCVob) F(camKeysFOR) F(targetKeysFOR) F(loopMode) F(splLerpMode) F(ignoreFORVobRotCam) F(ignoreFORVobRotTarget) F(adaptToSurroundings)
  F(easeToFirstKey) F(easeFromLastKey) F(totalTime) F(autoCamFocusVobName) F(autoCamPlayerMovable) F(autoCamUntriggerOnLastKey)
  F(autoCamUntriggerOnLastKeyDelay) F(camKeysRefVob) F(targetKeysRefVob) F(evMsgProcessList) F(posKeys) F(targetKeys) F(paused) F(hasBeenTriggered)
  F(hasBeenUntriggered) F(triggerQueued) F(queuedVob) F(keysPreProcessed) F(started) F(gotoTimeMode) F(initialized) F(easeToFirstKeyNotPossible)
  F(easeFromLastKeyNotPossible) F(autoCamPlayerMovable_BAK) F(autoAdjustTime) F(avgFPS) F(avgFPSNumFrames) F(actTimeCam) F(csTime)
  F(unTriggerDelayTime) F(lerpDirSign) F(timeToReach) F(timeToReachScale) F(camFOVSetBy) F(angleRollDegSetBy) F(globalTimeScaleSetBy)
  F(d_testCS) F(camRefVobPose) F(targetRefVobPose) F(posSpl) F(targetSpl) F(LerpFuncCam) F(LerpFuncTarget) F(initialPoseCamRefVob)
  F(initialPoseTargetRefVob) F(actTargetFocus) E
X(zCCamTrj_KeyFrame, zCVob) F(time) F(angleRollDeg) F(camFOVScale) F(motionType) F(motionTypeFOV) F(motionTypeRoll) F(motionTypeTimeScale)
  F(timeIsFixed) F(tension) F(bias) F(continuity) F(timeScale) F(originalPose) F(actPose) F(adjusted) F(cscam) F(type) E
X(oCVisualFX, zCEffect) F(visName_S) F(visSize_S) F(visAlpha) F(visAlphaBlendFunc_S) F(visTexAniFPS) F(visTexAniIsLooping) F(emTrjMode_S)
  F(emTrjOriginNode_S) F(emTrjTargetNode_S) F(emTrjTargetRange) F(emTrjTargetAzi) F(emTrjTargetElev) F(emTrjNumKeys) F(emTrjNumKeysVar)
  F(emTrjAngleElevVar) F(emTrjAngleHeadVar) F(emTrjKeyDistVar) F(emTrjLoopMode_S) F(emTrjEaseFunc_S) F(emTrjEaseVel) F(emTrjDynUpdateDelay)
  F(emTrjDynUpdateTargetOnly) F(emFXCreate_S) F(emFXInvestOrigin_S) F(emFXInvestTarget_S) F(emFXTriggerDelay) F(emFXCreatedOwnTrj)
  F(emActionCollDyn_S) F(emActionCollStat_S) F(emFXCollStat_S) F(emFXCollDyn_S) F(emFXCollDynPerc_S) F(emFXCollStatAlign_S) F(emFXCollDynAlign_S)
  F(emFXLifeSpan) F(emCheckCollision) F(emAdjustShpToOrigin) F(emInvestNextKeyDuration) F(emFlyGravity) F(emSelfRotVel_S) F(userString)
  F(lightPresetName) F(sfxID) F(sfxIsAmbient) F(sendAssessMagic) F(secsPerDamage) F(dScriptEnd) F(visSize) F(emTrjMode) F(emActionCollDyn)
  F(emActionCollStat) F(emSelfRotVel) F(emTrjEaseFunc) F(emTrjLoopMode) F(fxState) F(root) F(parent) F(fxInvestOrigin) F(fxInvestTarget) F(ai)
  F(fxList) F(childList) F(emKeyList) F(vobList) F(ignoreVobList) F(allowedCollisionVobList) F(collidedVobs) F(queuedCollisions) F(trajectory)
  F(earthQuake) F(screenFX) F(screenFXTime) F(screenFXDir) F(orgNode) F(targetNode) F(lastSetVisual) F(origin) F(inflictor) F(target) F(light)
  F(lightRange) F(sfx) F(sfxHnd) F(fxName) F(fxBackup) F(lastSetKey) F(actKey) F(collisionTime) F(deleteTime) F(damageTime)
  F(targetPos) F(lastTrjDir) F(keySize) F(actSize) F(castEndSize) F(nextLevelTime) F(easeTime) F(age) F(trjUpdateTime) F(emTrjDist) F(trjSign)
  F(levelTime) F(lifeSpanTimer) F(fxStartTime) F(oldFovX) F(oldFovY) F(collisionOccured) F(showVisual) F(isChild) F(isDeleted) F(initialized)
  F(shouldDelete) F(lightning) F(fxInvestOriginInitialized) F(fxInvestTargetInitialized) F(fxInvestStopped) F(timeScaled) F(fovMorph) F(level)
  F(collisionCtr) F(queueSetLevel) F(damage) F(damageType) F(spellType) F(spellCat) F(spellTargetTypes) F(savePpsValue) F(saveVisSizeStart) F(emTrjFollowHitLastCheck) F(bIsProjectile) F(bPfxMeshSetByVisualFX) F(m_bAllowMovement) F(m_fSleepTimer) E
X(oCItem, oCVob) F(idx) F(name) F(nameID) F(hitp) F(max_hitp) F(mainflag) F(flags) F(weight) F(value) F(damageTypes) F(damageTotal) F(damage) F(wear)
  F(protection) F(nutrition) F(cond_atr) F(cond_value) F(change_atr) F(change_value) F(magic) F(on_equip) F(on_unequip) F(onState) F(owner)
  F(ownerGuild) F(disguiseGuild) F(file) F(visual_change) F(effectName) F(visual_skin) F(scemeName) F(sndMat) F(munition) F(spell) F(range)
  F(mag_circle) F(description) F(text) F(count) F(inv_zbias) F(inv_rotx) F(inv_roty) F(inv_rotz) F(inv_animate) F(amount) F(instanz)
  F(c_manipulation) F(last_manipulation) F(magic_value) F(effectVob) F(next) E
X(oCNpc, oCVob) F(idx) F(name) F(slot) F(effect) F(npcType) F(variousFlags) F(attribute) F(hitChance) F(protection) F(damage) F(damagetype) F(guild)
  F(level) F(mission) F(fighttactic) F(fmode) F(voice) F(voicePitch) F(mass) F(daily_routine) F(startAIState) F(spawnPoint) F(spawnDelay) F(senses)
  F(senses_range) F(aiscriptvars) F(wpname) F(experience_points) F(experience_points_next_level) F(learn_points) F(bodyStateInterruptableOverride)
  F(noFocus) F(parserEnd) F(bloodEnabled) F(bloodDistance) F(bloodAmount) F(bloodFlow) F(bloodEmitter) F(bloodTexture) F(didHit) F(didParade)
  F(didShoot) F(hasLockedEnemy) F(isDefending) F(wasAiming) F(lastAction) F(enemy) F(speedTurn) F(foundFleePoint) F(reachedFleePoint) F(vecFlee)
  F(posFlee) F(waypointFlee) F(rbt) F(timedOverlays) F(talents) F(spellMana) F(magFrontier) F(state) F(inventory2) F(trader) F(tradeNpc)
  F(rangeToPlayer) F(listOfVoiceHandles) F(voiceIndex) F(effectList) F(showaidebug) F(showNews) F(csAllowedAsRole) F(isSummoned) F(respawnOn)
  F(movlock) F(drunk) F(mad) F(overlay_wounded) F(inOnDamage) F(autoremoveweapon) F(openinventory) F(askroutine) F(spawnInRange) F(body_TexVarNr)
  F(body_TexColorNr) F(head_TexVarNr) F(teeth_TexVarNr) F(guildTrue) F(drunk_heal) F(mad_heal) F(spells) F(bodyState) F(m_bAniMessageRunning)
  F(instanz) F(mds_name) F(body_visualName) F(head_visualName) F(model_scale) F(model_fatness) F(namenr) F(hpHeal) F(manaHeal) F(swimtime)
  F(divetime) F(divectr) F(fireVob) F(fireDamage) F(fireDamageTimer) F(attitude) F(tmp_attitude) F(attTimer) F(knowsPlayer)
  F(percActive) F(percActiveTime) F(percActiveDelta) F(overrideFallDownHeight) F(fallDownHeight) F(fallDownDamage) F(mag_book) F(activeSpells)
  F(lastHitSpellID) F(lastHitSpellCat) F(activeOverlays) F(askbox) F(askYes) F(askNo) F(canTalk) F(talkOther) F(info) F(news) F(curMission)
  F(knownNews) F(carry_vob) F(interactMob) F(interactItem) F(interactItemCurrentState) F(interactItemTargetState) F(script_aiprio)
  F(old_script_state) F(human_ai) F(anictrl) F(route) F(damageMul) F(csg) F(lastLookMsg) F(lastPointMsg) F(vobList) F(pickvobdelay)
  F(focus_vob) F(invSlot) F(tmpSlotList) F(fadeAwayTime) F(respawnTime) F(selfDist) F(fightRangeBase) F(fightRangeFist) F(fightRangeG)
  F(fight_waitTime) F(fight_waitForAniEnd) F(fight_lastStrafeFrame) F(soundType) F(soundVob) F(soundPosition) F(playerGroup) E
X(oCMOB, oCVob) F(name) F(hitp) F(damage) F(isDestroyed) F(moveable) F(takeable) F(focusOverride) F(sndMat) F(visualDestroyed) F(ownerStr)
  F(ownerGuildStr) F(owner) F(ownerGuild) F(focusNameIndex) F(ignoreVobList) E
X(oCMobInter, oCMOB) F(optimalPosList) F(triggerTarget) F(useWithItem) F(sceme) F(conditionFunc) F(onStateFuncName) F(state) F(state_num)
  F(state_target) F(rewind) F(mobStateAni) F(npcStateAni) F(npcsMax) F(npcsNeeded) F(npcsCurrent) F(tmpState) F(tmpStateChanged) F(Direction)
  F(onInterruptReturnToSlotPos) F(startPos) F(aniCombHeight) F(inUseVob) F(timerEnd) E
X(oCMobBed, oCMobInter) F(addName) E
X(oCMobItemSlot, oCMobInter) F(insertedItem) F(removeable) E
X(oCMobLockable, oCMobInter) F(locked) F(autoOpen) F(pickLockNr) F(keyInstance) F(pickLockStr) E
X(oCMobContainer, oCMobLockable) F(contains) F(items) F(containList) E
X(oCMobDoor, oCMobLockable) F(addName) E
X(oCMobFire, oCMobInter) F(fireSlot) F(fireVobtreeName) F(fireVobtree) E
X(oCMobLadder, oCMobInter) F(Interacting) F(PrevAction) E
X(zCVobLightData, None) F(rangeAniScaleList) F(colorAniList) F(lensFlareFXNo) F(lensFlareFX) F(range) F(rangeInv) F(rangeBackup)
  F(rangeAniActFrame) F(rangeAniFPS) F(colorAniFPS) F(spotConeAngleDeg) F(isStatic) F(rangeAniSmooth) F(rangeAniLoop)
  F(colorAniSmooth) F(colorAniLoop) F(isTurnedOn) F(lightQuality) F(lightType) F(m_bCanMove) E
X(oCNpc_States, None) F(name) F(npc) F(curState) F(nextState) F(lastAIState) F(hasRoutine) F(rtnChanged) F(rtnBefore) F(rtnNow) F(rtnRoute)
  F(rtnOverlay) F(rtnOverlayCount) F(walkmode_routine) F(weaponmode_routine) F(startNewRoutine) F(aiStateDriven) F(aiStatePosition) F(parOther)
  F(parVictim) F(parItem) E
X(TNpcAIState, None) F(index) F(loop) F(end) F(timeBehaviour) F(restTime) F(phase) F(valid) F(name) F(stateTime) F(prgIndex) F(isRtnState) E
X(TNpcSlot, None) F(name) F(inInventory) F(tmpLevel) F(itemName) F(vob) E
X(TNpcPerc, None) F(percID) F(percFunc) E
X(oCNpc::oTRobustTrace, None) F(stand) F(dirChoosed) F(exactPosition) F(targetReached) F(standIfTargetReached) F(waiting) F(isObstVobSmall)
  F(targetVisible) F(useChasmChecks) F(targetPos) F(targetVob) F(obstVob) F(targetDist) F(lastTargetDist) F(maxTargetDist) F(dirTurn) F(timer)
  F(dirFirst) F(dirLastAngle) F(lastDirections) F(frameCtr) F(targetPosCounter) F(targetPosIndex) F(checkVisibilityTime)
  F(positionUpdateTime) F(failurePossibility) E
X(oCNpc::oCNpcTimedOverlay, None) F(mdsOverlayName) F(timer) E
X(oCNpcTalent, None) F(m_talent) F(m_skill) F(m_value) E
X(oCMag_Book, None) F(spells) F(spellitems) F(wld) F(owner) F(model) F(spellnr) F(MAG_HEIGHT) F(active) F(remove_all) F(in_movement)
  F(show_handsymbol) F(step) F(action) F(fullangle) F(open) F(open_delay_timer) F(show_particles) F(targetdir) F(t1) F(targetpos) F(startpos)
  F(nextRegister) F(keys) E
X(oCSpell, None) F(keyNo) F(effect) F(controlWarnFX) F(spellCaster) F(spellCasterNpc) F(spellTarget) F(spellTargetNpc) F(saveNpc) F(manaTimer)
  F(manaInvested) F(spellLevel) F(spellStatus) F(spellID) F(spellInfo) F(spellEnabled) F(spellInitDone) F(timerEffect) F(canBeDeleted) F(up)
  F(hoverY) F(hoverOld) F(hoverDir) F(spellEnergy) F(manaInvestTime) F(damagePerLevel) F(damageType) F(spellType) F(canTurnDuringInvest)
  F(canChangeTargetDuringInvest) F(isMultiEffect) F(targetCollectAlgo) F(targetCollectType) F(targetCollectRange) F(targetCollectAzi)
  F(targetCollectElev) E
X(oCNpcInventory, oCItemContainer) F(owner) F(packAbility) F(inventory) F(packString) F(maxSlots) E
X(oCItemContainer, None) F(contents) F(npc) F(titleText) F(invMode) F(selectedItem) F(offset) F(maxSlotsCol) F(maxSlotsColScr) F(maxSlotsRow)
  F(maxSlotsRowScr) F(maxSlots) F(marginTop) F(marginLeft) F(frame) F(right) F(ownList) F(prepared) F(passive) F(TransferCount) F(viewTitle)
  F(viewBack) F(viewItem) F(viewItemActive) F(viewItemHightlighted) F(viewItemActiveHighlighted) F(viewItemInfo) F(viewItemInfoItem) F(textView)
  F(viewArrowAtTop) F(viewArrowAtBottom) F(rndWorld) F(posx) F(posy) F(m_bManipulateItemsDisabled) F(m_bCanTransferMoreThanOneItem) E
X(oCMagFrontier, None) F(warningFX) F(shootFX) F(npc) F(isWarning) F(isShooting) E
X(zCMover::zTMov_Keyframe, None) F(pos) F(quat) E
X(zCVobScreenFX::zTScreenFXSet, None) F(weight) F(velo) F(color) F(fovDeg) F(visible) F(texName) F(texAniFPS) F(blendFunc) E
X(zCRigidBody, None) F(mass) F(massInv) F(iBody) F(iBodyInv) F(xPos) F(RDir) F(PLinMom) F(LAngMom) F(iInv) F(v) F(omega) F(force) F(torque)
  F(gravityScale) F(slideDir) F(slideAngle) F(gravityOn) F(collisionHad) F(mode) F(justSetSliding) E
X(zCEventManager, None) F(cleared) F(active) F(cutscene) F(messageList) F(hostVob) E
X(zCEventMessage, None) F(subType) F(inCutscene) E
X(oCNpcMessage, zCEventMessage) F(targetVobName) F(highPriority) F(deleted) F(inUse) E
X(oCMsgDamage, oCNpcMessage) F(descDamage) E
X(oCMsgWeapon, oCNpcMessage) F(targetMode) F(duringRun) F(initDone) F(firstTime) F(useFist) F(showMagicCircle) F(ani) E
X(oCMsgMovement, oCNpcMessage) F(targetName) F(route) F(targetVob) F(targetPos) F(angle) F(timer) F(targetMode) F(ani) E
X(oCMsgAttack, oCNpcMessage) F(combo) F(target) F(hitAni) F(startFrame) F(enableNextHit) F(reachedTarget) E
X(oCMsgUseItem, oCNpcMessage) F(vob) F(ani) F(state) E
X(oCMsgState, oCNpcMessage) F(function) F(minutes) F(instance) F(wp) F(timer) F(other) F(victim) F(endOldState) F(inRoutine) E
X(oCMsgManipulate, oCNpcMessage) F(name) F(slot) F(targetVob) F(flag) F(aniCombY) E
X(oCMsgConversation, oCNpcMessage) F(text) F(name) F(target) F(targetPos) F(ani) F(handle) F(timer) F(number) F(f_no) F(f_yes) E
X(oCMsgMagic, oCNpcMessage) F(what) F(level) F(removeSymbol) F(manaInvested) F(energyLeft) F(target) F(targetPos) F(activeSpell) E
X(oCMobMsg, zCEventMessage) F(npc) F(from) F(to) F(playAni) E
X(zCEventCore, zCEventMessage) F(otherVob) F(vobInstigator) F(damage) F(damageType) F(inflictorVob) F(hitLocation) E
X(zCEventMover, zCEventMessage) F(gotoFixedKeyframe) E
X(zCAIBase, None) E
X(zCAIBaseSound, zCAIBase) F(slideSoundOn) E
X(zCAIPlayer, zCAIBase) F(config) F(vob) F(model) F(world) F(centerPos) F(feetY) F(headY) F(aboveFloor) F(waterLevel) F(velocityLen2) F(velocity)
  F(fallDownDistanceY) F(fallDownStartY) F(slidePolyNormal) F(checkWaterCollBodyLen) F(modelHeadNode) F(zMV_DO_SURFACE_ALIGN)
  F(zMV_DO_DETECT_WALK_STOP_CHASM) F(zMV_DO_WALL_SLIDING) F(zMV_DO_HEIGHT_CORRECTION) F(cdStatOriginal) F(cdStat) F(startFXModelLandDust)
  F(forceModelHalt) F(autoRollEnabled) F(modelAnisInPlace) F(oldState) F(state) F(oldWaterLevel) F(m_eCollObjectState) F(m_eCollObjectStateOld)
  F(bloodVobList) F(bleedingPerc) F(bleedingLastPos) F(bleedingNextDist) F(weaponTrailVob) F(waterRingVob) F(waterRingTimer) F(autoRollPos)
  F(autoRollPosDest) F(autoRollSpeed) F(autoRollMaxAngle) F(dummyLastVar) F(bloodDefaultTexName) E
X(oCAniCtrl_Human, zCAIPlayer) F(angle_slide1) F(angle_slide2) F(angle_heading) F(angle_horiz) F(angle_ground) F(npc) F(targetVob) F(stopTurnVob)
  F(stopTurnVobSign) F(hitlimb) F(actionMode) F(wmode) F(wmode_last) F(wmode_selected) F(changeweapon) F(walkmode) F(nextwalkmode)
  F(lastRunWalkSneak) F(always_walk) F(do_jump) F(defaultSurfaceAlign) F(autoRollDirection) F(lookTargetx) F(lookTargety) F(distance) F(hitpos)
  F(limbname) F(paradeBeginFrame) F(paradeEndFrame) F(canEnableNextCombo) F(endCombo) F(comboCanHit) F(hitPosUsed) F(hitGraphical)
  F(canDoCollisionFX) F(comboNr) F(comboMax) F(lastHitAniFrame) F(hitAniID) F(hitTarget) F(comboInfo) F(anioffset_lastper) F(anioffset_thisper)
  F(anioffset) F(anioffset_ani) F(s_dead1) F(s_dead2) F(s_hang) F(t_hang_2_stand) F(s_run) F(t_run_2_runl) F(t_runl_2_run) F(s_runl)
  F(t_runl_2_runr) F(t_runr_2_runl) F(s_runr) F(t_runr_2_run) F(t_runturnl) F(t_runturnr) F(t_runstrafel) F(t_runstrafer) F(t_run_2_runbl)
  F(t_runbl_2_run) F(s_runbl) F(t_runbl_2_runbr) F(t_runbr_2_runbl) F(s_runbr) F(t_runbr_2_run) F(t_jumpb) F(t_run_2_walk) F(t_walk_2_run)
  F(t_run_2_sneak) F(t_sneak_2_run) F(s_walk) F(t_walk_2_walkl) F(t_walkl_2_walk) F(s_walkl) F(t_walkl_2_walkr) F(t_walkr_2_walkl) F(s_walkr)
  F(t_walkr_2_walk) F(t_walkturnl) F(t_walkturnr) F(t_walkstrafel) F(t_walkstrafer) F(t_walk_2_walkbl) F(t_walkbl_2_walk) F(s_walkbl)
  F(t_walkbl_2_walkbr) F(t_walkbr_2_walkbl) F(s_walkbr) F(t_walkbr_2_walk) F(t_runl_2_jump) F(t_runr_2_jump) F(t_jump_2_runl) F(t_stand_2_jumpuplow)
  F(s_jumpuplow) F(t_jumpuplow_2_stand) F(t_stand_2_jumpupmid) F(s_jumpupmid) F(t_jumpupmid_2_stand) F(s_sneak) F(t_sneak_2_sneakl)
  F(t_sneakl_2_sneak) F(s_sneakl) F(t_sneakl_2_sneakr) F(t_sneakr_2_sneakl) F(s_sneakr) F(t_sneakr_2_sneak) F(t_sneakturnl) F(t_sneakturnr)
  F(t_sneakstrafel) F(t_sneakstrafer) F(t_sneak_2_sneakbl) F(t_sneakbl_2_sneak) F(s_sneakbl) F(t_sneakbl_2_sneakbr) F(t_sneakbr_2_sneakbl)
  F(s_sneakbr) F(t_sneakbr_2_sneak) F(t_walkl_2_aim) F(t_walkr_2_aim) F(t_walk_2_aim) F(s_aim) F(t_aim_2_walk) F(t_hitl) F(t_hitr) F(t_hitback)
  F(t_hitf) F(s_hitf) F(t_aim_2_defend) F(s_defend) F(t_defend_2_aim) F(t_paradeL) F(t_paradeM) F(t_paradeS) F(t_hitfrun) F(t_stumble) F(t_stumbleb)
  F(t_fallen_2_stand) F(t_fallenb_2_stand) F(t_walk_2_walkwl) F(t_walkwl_2_walk) F(s_walkwl) F(t_walkwl_2_walkwr) F(t_walkwr_2_walkwl) F(s_walkwr)
  F(t_walkwr_2_walk) F(t_walk_2_walkwbl) F(t_walkwbl_2_walk) F(s_walkwbl) F(t_walkwbl_2_walkwbr) F(t_walkwbr_2_walkwbl) F(s_walkwbr)
  F(t_walkwbr_2_walk) F(_s_walk) F(_t_walk_2_walkl) F(_t_walkl_2_walk) F(_s_walkl) F(_t_walkl_2_walkr) F(_t_walkr_2_walkl) F(_s_walkr)
  F(_t_walkr_2_walk) F(_t_turnl) F(_t_turnr) F(_t_strafel) F(_t_strafer) F(_t_walk_2_walkbl) F(_t_walkbl_2_walk) F(_s_walkbl) F(_t_walkbl_2_walkbr)
  F(_t_walkbr_2_walkbl) F(_s_walkbr) F(_t_walkbr_2_walk) F(s_jumpstand) F(t_stand_2_jumpstand) F(t_jumpstand_2_stand) F(_t_jumpb) F(_t_stand_2_jump)
  F(_s_jump) F(t_jump_2_stand) F(_t_stand_2_jumpup) F(_s_jumpup) F(_t_jumpup_2_falldn) F(_t_jump_2_falldn) F(t_walkwl_2_swimf) F(s_swimf)
  F(t_swimf_2_walkwl) F(t_walkwbl_2_swimb) F(s_swimb) F(t_swimb_2_walkwbl) F(t_swimf_2_swim) F(s_swim) F(t_swim_2_swimf) F(t_swim_2_swimb)
  F(t_swimb_2_swim) F(t_warn) F(t_swim_2_dive) F(s_dive) F(t_divef_2_swim) F(t_dive_2_divef) F(s_divef) F(t_divef_2_dive) F(t_dive_2_drowned)
  F(s_drowned) F(t_swimturnl) F(t_swimturnr) F(t_diveturnl) F(t_diveturnr) F(_t_walkl_2_aim) F(_t_walkr_2_aim) F(_t_walk_2_aim) F(_s_aim)
  F(_t_aim_2_walk) F(_t_hitl) F(_t_hitr) F(_t_hitback) F(_t_hitf) F(_t_hitfstep) F(_s_hitf) F(_t_aim_2_defend) F(_s_defend) F(_t_defend_2_aim)
  F(_t_paradeL) F(_t_paradeM) F(_t_paradeS) F(_t_hitfrun) F(t_stand_2_iaim) F(s_iaim) F(t_iaim_2_stand) F(t_iaim_2_idrop) F(s_idrop)
  F(t_idrop_2_stand) F(t_iaim_2_ithrow) F(s_ithrow) F(t_ithrow_2_stand) F(t_stand_2_iget) F(s_iget) F(t_iget_2_stand) F(s_oget) F(_t_stand_2_torch)
  F(_s_torch) F(_t_torch_2_stand) F(hitani) F(help) F(help1) F(help2) F(s_fall) F(s_fallb) F(s_fallen) F(s_fallenb) F(s_falldn) F(_t_runl_2_jump)
  F(_t_runr_2_jump) F(_t_jump_2_runl) F(s_look) F(s_point) F(dummy1) F(dummy2) F(dummy3) F(dummy4) F(s_weapon) F(togglewalk) F(t_stand_2_cast)
  F(s_cast) F(t_cast_2_shoot) F(t_cast_2_stand) F(s_shoot) F(t_shoot_2_stand) F(dummyLastVar) E
X(oCAIHuman, oCAniCtrl_Human) F(ignoreVobList) F(aiCam) F(forcejump) F(lookedAround) F(sprintActive) F(crawlActive) F(showai) F(startObserveIntruder)
  F(dontKnowAniPlayed) F(spellReleased) F(spellCastedLastFrame) F(eyeBlinkActivated) F(thirdPersonFallback) F(createFlyDamage) E
X(oCAISound, zCAIBase) F(slideSoundOn) E
X(oCAIArrowBase, oCAISound) F(ignoreVobList) F(collisionOccured) F(timeLeft) F(vob) F(startDustFX) F(trailVob) F(trailStrip) F(trailActive)
  F(trailTime) F(hasHit) E
X(oCAIArrow, oCAIArrowBase) F(arrow) F(owner) F(removeVob) F(targetNPC) E
X(oCAIDrop, oCAISound) F(ignoreVobList) F(vob) F(owner) F(collisionOccured) F(timer) F(count) E
X(oCAIVobMove, oCAISound) F(vob) F(owner) F(ignoreVobList) E
X(oCAIVobMoveTorch, oCAIVobMove) F(timer) E
X(zCAICamera, zCAIBase) F(d_showDots) F(pathDetectCollision) F(bestRange) F(minRange) F(maxRange) F(bestRotX) F(minRotX) F(maxRotX) F(bestRotY)
  F(minRotY) F(maxRotY) F(bestRotZ) F(minRotZ) F(maxRotZ) F(rotOffsetX) F(rotOffsetY) F(rotOffsetZ) F(focusOffsetX) F(focusOffsetY) F(focusOffsetZ)
  F(veloTrans) F(veloRot) F(translate) F(rotate) F(collision) F(endOfDScript) F(targetVobList) F(camVob) F(target) F(targetAlpha) F(numTargets)
  F(oldCamSys) F(sysChanged) F(playerIsMovable) F(followIdealPos) F(dialogCamDuration) F(numOUsSpoken) F(numDialogCamTakes) F(lastNumDialogCamTakes)
  F(lastDialogCamSide) F(firstSpeakerWasPC) F(dialogCam) F(lastPresetName) F(raysCasted) F(underWater) F(inCutsceneMode) F(debugS) F(showPath)
  F(focusVob) F(ctrlDot) F(pathSearch) F(moveTracker) F(evasionSearchReport) F(curcammode) F(npcVolumeRangeOffset) F(camDistOffset)
  F(camSysFirstPos) F(firstPerson) F(targetInPortalRoom) E
X(oCAICamera, zCAIBase) F(localTimer) E
X(oCVisualFXAI, zCAIBase) F(vob) F(delete_it) E
X(zCModel, None) F(m_listOfVoiceHandles) F(homeVob) F(modelProtoList) F(nodeList) F(meshSoftSkinList)
  F(aniAttachList) F(attachedVobList) F(startedVobFX) F(aniMeshLibList) F(meshLibList) F(lastTimeBBox3DTreeUpdate) F(occuredAniEvents) F(bbox3D)
  F(bbox3DLocalFixed) F(bbox3DCollDet) F(n_bIsInMobInteraction) F(fatness) F(modelScale) F(aniTransScale) F(rootPosLocal)
  F(vobTrans) F(vobTransRing) F(newAniStarted) F(m_bSmoothRootNode) F(relaxWeight) F(m_bDrawHandVisualsOnly) F(modelVelocity)
  F(actVelRingPos) F(modelVelRing) F(isVisible) F(isFlying) F(randAnisEnabled) F(lerpSamples) F(modelScaleOn) F(doVobRot) F(nodeShadowEnabled)
  F(dynLightMode) F(timeScale) F(aniHistoryList) E
X(zCModelAniActive, None) F(protoAni) F(nextAni) F(advanceDir) F(actFrame) F(actAniEvent) F(combAniX) F(combAniY) F(isFadingOut) F(isFirstTime)
  F(nextAniOverride) F(blendInOverride) F(blendOutOverride) F(lastPos) F(thisPos) F(lastRotQuat) F(thisRotQuat) F(freezeRotQuat) F(rotFirstTime)
  F(transWeight) F(aniAttachment) F(randAniTimer) E
X(TMobOptPos, None) F(trafo) F(distance) F(npc) F(nodeName) E
X(zCCSBlockBase, None) E
X(zCCSBlock, zCCSBlockBase) F(blocks) F(roleName) E
X(zCCutscene, zCCSBlock) F(lastCheckResult) F(roleList) F(roleEvMList) F(roleVobList) F(mainRoleVob) F(properties) F(ownerPlayer) F(actualBlockNum)
  F(actualBlock) E
X(zCCSCutsceneContext, zCCutscene) F(lastPlayResult) F(allowedToPlay) F(alternativeStageVob) F(wasTriggered) F(isCutscene) F(loaded) F(reference)
  F(stage) F(poolItem) F(lastTimeStamp) F(lastTimePoint) E
X(zCWorld, None) F(traceRayReport) F(ownerSession) F(csPlayer) F(m_strlevelName) F(compiled) F(compiledEditorMode) F(traceRayIgnoreVobFlag)
  F(m_bIsInventoryWorld) F(worldRenderMode) F(wayNet) F(masterFrameCtr) F(vobFarClipZ) F(vobFarClipZScalability) F(traceRayVobList)
  F(traceRayTempIgnoreVobList) F(renderingFirstTime) F(showWaynet) F(showTraceRayLines) F(progressBar) F(unarchiveFileLen)
  F(unarchiveStartPosVobtree) F(perFrameCallbackList) F(skyControlerIndoor) F(skyControlerOutdoor) F(activeSkyControler)
  F(zoneGlobalList) F(zoneActiveList) F(zoneLastClassList) F(addZonesToWorld) F(showZonesDebugInfo) F(cbspTree) F(activeVobList) F(walkList) E
X(oCWorld, zCWorld) F(worldFilename) F(worldName) F(voblist) F(voblist_npcs) F(voblist_items) E
X(oCWorldTimer, None) F(worldTime) F(day) E
X(oCGame, None) F(cliprange) F(fogrange) F(inScriptStartup) F(inLoadSaveGame) F(inLevelChange) F(array_view) F(array_view_visible)
  F(array_view_enabled) F(savegameManager) F(game_text) F(load_screen) F(save_screen) F(pause_screen) F(hpBar) F(swimBar) F(manaBar) F(focusBar)
  F(showPlayerStatus) F(game_drawall) F(game_frameinfo) F(game_showaniinfo) F(game_showwaynet) F(game_testmode) F(game_editwaynet) F(game_showtime)
  F(game_showranges) F(drawWayBoxes) F(scriptStartup) F(showFreePoints) F(showRoutineNpc) F(loadNextLevel) F(loadNextLevelName)
  F(loadNextLevelStart) F(startpos) F(gameInfo) F(pl_light) F(pl_lightval) F(wldTimer) F(timeStep) F(singleStep) F(guilds) F(infoman) F(newsman)
  F(svmman) F(trademan) F(portalman) F(spawnman) F(music_delay) F(watchnpc) F(m_bWorldEntered) F(m_fEnterWorldTimer) F(initial_hour)
  F(initial_minute) F(debugInstances) F(debugChannels) F(debugAllInstances) F(oldRoutineDay) F(objRoutineList) F(currentObjectRoutine)
  F(progressBar) F(visualList) E
X(oCSpawnManager, None) F(spawnList) F(spawningEnabled) F(camPos) F(insertTime) F(spawnFlags) E
X(oCRtnManager, None) F(indexStart) F(indexEnd) F(world) F(nextEntryNode) F(rtnList) F(wayboxListX) F(wayboxListY) F(wayboxListZ) F(activeList)
  F(wayboxList) E
X(oCRtnEntry, None) F(hour1) F(min1) F(hour2) F(min2) F(f_script) F(wpname) F(instance) F(poi) F(npc) F(cutscene) F(overlay) E
X(oCInfo, None) F(next) F(name) F(pd) F(told) F(instance) F(listChoices) E
X(oCGuilds, None) F(size) F(attitude) E
X(oCPortalRoomManager, None) F(oldPlayerPortal) F(curPlayerPortal) F(oldPlayerRoom) F(curPlayerRoom) F(portals) E
X(oCPortalRoom, None) F(portalName) F(ownerNpc) F(ownerGuild) E
X(oCInformationManager, None) F(LastMethod) F(DlgStatus) F(DlgTrade) F(DlgChoice) F(Npc) F(Player) F(Info) F(IsDone) F(IsWaitingForEnd)
  F(IsWaitingForScript) F(IsWaitingForOpen) F(IsWaitingForClose) F(IsWaitingForSelection) F(MustOpen) F(IndexBye) F(ImportantCurrent)
  F(ImportantMax) F(Mode) E
X(zCSkyControler, None) F(polyLightCLUTPtr) F(cloudShadowScale) F(m_bColorChanged) F(m_enuWeather) F(backgroundColor) F(fillBackground)
  F(backgroundTexture) F(relightCtr) F(lastRelightTime) F(m_fRelightTime) E
X(zCSkyControler_Mid, zCSkyControler) F(underwaterFX) F(underwaterColor) F(underwaterFarZ) F(underwaterStartTime) F(oldFovX) F(oldFovY)
  F(vobUnderwaterPFX) F(scrPoly) F(scrPolyMesh) F(scrPolyAlpha) F(scrPolyColor) F(scrPolyAlphaFunc) E
X(zCSkyControler_Outdoor, zCSkyControler_Mid) F(initDone) F(masterTime) F(masterTimeLast) F(masterState) F(state0) F(state1) F(stateList)
  F(dayCounter) F(fogColorDayVariations) F(fogColorDayVariations2) F(m_fSkyScale) F(m_bSkyScaleChanged) F(m_overrideColor) F(m_bOverrideColorFlag)
  F(m_bDontRain) F(m_bLevelChanged) F(m_bDarkSky) F(resultFogScale) F(heightFogMinY) F(heightFogMaxY) F(userFogFar) F(resultFogNear) F(resultFogFar)
  F(resultFogSkyNear) F(resultFogSkyFar) F(resultFogColor) F(resultFogColorOverride) F(userFarZScalability) F(skyLayerState) F(skyLayer)
  F(skyLayerRainClouds) F(skyCloudLayerTex) F(m_bSunVisible) F(m_fFadeScale) F(vobSkyPFX) F(skyPFXTimer) F(m_bIsMainControler) F(m_bWindVec)
  F(rainFX) E
X(zCSkyControler_Outdoor::zTRainFX, None) F(outdoorRainFX) F(camLocationHint) F(outdoorRainFXWeight) F(soundVolume) F(timerInsideSectorCantSeeOutside)
  F(timeStartRain) F(timeStopRain) F(renderLightning) F(m_bRaining) F(m_iRainCtr) E
X(zCSkyState, None) F(time) F(polyColor) F(fogColor) F(domeColor1) F(domeColor0) F(fogDist) F(sunOn) F(cloudShadowOn) F(layer) E
X(zCSkyLayer, None) F(skyPolyMesh) F(skyPoly) F(skyTexOffs) F(skyDomeMesh) F(skyMode) E
X(oCInfo::Tpd, None) F(npc) F(nr) F(important) F(conditions) F(information) F(description) F(trade) F(permanent) E
X(zCWaypoint, None) F(waterDepth) F(underWater) F(pos) F(dir) F(name) F(wpvob)
  F(wayList) E
X(zCWay, None) F(cost) F(chasmDepth) F(chasm) F(jump) F(left) F(right) E
X(oCWay, zCWay) F(ladder) F(door) E
X(zCWayNet, None) F(world) E
X(zCRoute, None) F(wayList) F(startwp) F(target) F(way) F(waynode) E
X(zCCSPlayer, None) F(lastProcessDay) F(lastProcessHour) F(processingListItem) F(processingCtr) F(debugInfoOnScreen) F(debugInfoScreen) F(timerCtr)
  F(playList) F(ownerManager) F(ownerWorld) E
X(CGameManager, None) F(oldAlphaBlendFunc) F(sysContextHandle) F(gameSession) F(backLoop) F(exitGame) F(exitSession) F(gameIdle) F(lastWorldWasGame)
  F(savegameManager) F(lastDatFileList) F(lastWorldList) F(backWorldRunning) F(backDatFileRunning) F(vidScreen) F(initScreen) F(introActive)
  F(dontStartGame) F(videoPlayer) F(videoPlayInGame) F(menu_chgkeys) F(menu_chgkeys_ext) F(menu_save_savegame) F(menu_load_savegame) F(playTime) E
X(oCMission::TMisStatus, None) F(vobID) F(status) F(startTime) E
