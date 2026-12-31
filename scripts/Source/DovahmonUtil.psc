Scriptname DovahmonUtil Hidden
{Dovahmon helper library, called from Dovahmon.dll.
Talks to the vanilla Bend Will quest (DLC2TameDragon) only through its own functions and properties.
No vanilla record or script is edited.}

; ---------------------------------------------------------------------------
; Entry points (dispatched by Dovahmon.dll after its menu closes)
; ---------------------------------------------------------------------------

; Capture: play the unsummon effect, remove it, then free it from Bend Will.
; abDelete is false for dragons placed by a plugin: those are only disabled, never deleted.
Function Capture(Actor akDragon, Bool abDelete) Global
	Vanish(akDragon, abDelete, Game.GetFormFromFile(0x056AC6, "Skyrim.esm") as Sound) ; MAGMysticismSoulTrapCapture
EndFunction

; Recall: the summoned dragon is always a dynamic (0xFF) reference, so it is deleted.
Function Recall(Actor akDragon) Global
	Vanish(akDragon, True, Game.GetFormFromFile(0x04E793, "Skyrim.esm") as Sound) ; MAGConjurePortal
EndFunction

; Fallen (permadeath): free the corpse from Bend Will, so no quest alias keeps it alive. It stays
; while the player is near (soul, loot); vanilla DeleteWhenAble() deletes it once its cell unloads.
; The DLL has already cleared the forced persistence Summon gave it.
Function Fallen(Actor akDragon) Global
	If akDragon
		ReleaseFromTameQuest(akDragon)
		akDragon.DeleteWhenAble()
	EndIf
EndFunction

; Defeat (faint mode): the summoned dragon was beaten. abDismount first gets the player off it.
; Bleedout (abCorpse false): free it from Bend Will, play the unsummon effect, delete it.
; abCorpse: it died anyway, so the corpse goes at once, with no soul or loot to farm.
Function Defeat(Actor akDragon, Bool abDismount, Bool abCorpse) Global
	If !akDragon
		Return
	EndIf
	If abDismount
		Actor player = Game.GetPlayer()
		player.Dismount()
		Int i = 0
		While player.IsOnMount() && i < 50
			Utility.Wait(0.1)
			i += 1
		EndWhile
	EndIf
	If abCorpse
		akDragon.Disable()
		akDragon.Delete()
		ReleaseFromTameQuest(akDragon)
	Else
		Recall(akDragon)
	EndIf
EndFunction

; Summon: akNew was placed (disabled) by the DLL; akOld is the previous summoned dragon or None.
; afX/afY/afZ is the landing spot as an offset from the player, afAngle the heading in degrees.
; akAllowWorld, when set, is a modded exterior worldspace to add to the vanilla tame list first.
; abTame is false where vanilla Bend Will doesn't work (Soul Cairn, Blackreach...): it is just an ally there.
; abStrip (faint mode) empties its inventory, so a summoned dragon carries nothing to farm.
Function Summon(Actor akNew, Actor akOld, Float afX, Float afY, Float afZ, Float afAngle, WorldSpace akAllowWorld, Bool abTame, Bool abStrip, String asBendWillBusy) Global
	If !akNew
		Return
	EndIf
	Actor player = Game.GetPlayer()
	DLC2TameDragonScript tameQuest = TameQuest()

	; Make it an ally while it is still disabled, so it can never attack the player.
	MakeAlly(akNew)
	If abStrip
		akNew.RemoveAllItems()
	EndIf
	akNew.MoveTo(player, afX, afY, afZ, False)
	akNew.SetAngle(0.0, 0.0, afAngle)

	; Free the vanilla tame slot from the previous dragon before taming the new one.
	If akOld
		ReleaseFromTameQuest(akOld)
	EndIf

	; Vanilla only tames in worldspaces listed in DLC2TameDragonAllowedWorldspaces.
	If tameQuest && akAllowWorld && !tameQuest.DLC2TameDragonAllowedWorldspaces.HasForm(akAllowWorld)
		tameQuest.DLC2TameDragonAllowedWorldspaces.AddForm(akAllowWorld)
	EndIf

	akNew.Enable(True)
	EffectShader fx = Game.GetFormFromFile(0x00CA86, "Dawnguard.esm") as EffectShader ; DLC1DragonSummonFXS
	If fx
		fx.Play(akNew, 3.0)
	EndIf
	Sound sfx = Game.GetFormFromFile(0x04E793, "Skyrim.esm") as Sound ; MAGConjurePortal
	If sfx
		sfx.Play(player)
	EndIf

	; Enter the vanilla tame state through the same function Bend Will's own effect calls,
	; so vanilla riding (and riding overhauls built on it) treat it as a normally tamed dragon.
	If tameQuest && abTame
		If IsSlotTaken(tameQuest.dragonAlias, akNew) || IsSlotTaken(tameQuest.dragonReleasedAlias, akNew)
			Debug.Notification(asBendWillBusy)
		Else
			tameQuest.TameDragon(akNew)
		EndIf
	EndIf

	; Send the previous dragon away last, once the new one is safe.
	If akOld
		Vanish(akOld, True, None)
	EndIf
EndFunction

; ---------------------------------------------------------------------------
; Internals
; ---------------------------------------------------------------------------

DLC2TameDragonScript Function TameQuest() Global
	Return Game.GetFormFromFile(0x0179E2, "Dragonborn.esm") as DLC2TameDragonScript ; DLC2TameDragon
EndFunction

Bool Function IsSlotTaken(ReferenceAlias akAlias, Actor akIgnore) Global
	Actor current = akAlias.GetActorRef()
	Return current && current != akIgnore && !current.IsDead()
EndFunction

Function MakeAlly(Actor akDragon) Global
	; Faction and actor-value changes are stored on this reference only, never on the shared base.
	akDragon.RemoveFromAllFactions()
	akDragon.AddToFaction(Game.GetFormFromFile(0x000DB1, "Skyrim.esm") as Faction) ; PlayerFaction
	akDragon.SetActorValue("Aggression", 0.0)
	akDragon.IgnoreFriendlyHits(True)
	akDragon.StopCombat()
	akDragon.StopCombatAlarm()
	akDragon.SetPlayerTeammate(True, False) ; what Bend Will's own effect does
EndFunction

; Removes the dragon from the vanilla tame quest so Bend Will keeps working afterwards.
Function ReleaseFromTameQuest(Actor akDragon) Global
	DLC2TameDragonScript tameQuest = TameQuest()
	If !tameQuest || !akDragon
		Return
	EndIf

	If tameQuest.dragonReleasedAlias.GetActorRef() == akDragon
		; Vanilla is already flying it away: stopping the release scene runs vanilla FinishRelease(),
		; which clears both aliases and resets the dragon.
		StopScene(tameQuest.DLC2TameDragonReleaseScene)
		Int i = 0
		While tameQuest.dragonReleasedAlias.GetActorRef() == akDragon && i < 20
			Utility.Wait(0.1)
			i += 1
		EndWhile
		If tameQuest.dragonReleasedAlias.GetActorRef() == akDragon
			tameQuest.dragonReleasedAlias.Clear()
		EndIf
	EndIf

	If tameQuest.dragonAlias.GetActorRef() == akDragon
		; Empty the alias before stopping the tame scenes: their end fragment (EndWait) then finds
		; no dragon and starts no release timer.
		tameQuest.dragonAlias.Clear()
		StopScene(tameQuest.DLC2TameDragonScene1)
		StopScene(tameQuest.DLC2TameDragonScene2)
		tameQuest.DragonDead() ; vanilla: cancels the pending release timer
	EndIf

	; Undo the tame state on the dragon itself (the same steps as vanilla FinishRelease).
	akDragon.SetRestrained(False)
	akDragon.RemoveSpell(tameQuest.DLC2TameDragonNoFlyAbility)
	akDragon.RemoveSpell(tameQuest.DLC2abCalmDragon)
	akDragon.SetActorValue("Variable01", 0.0)
	akDragon.SetPlayerTeammate(False)
	akDragon.SetCrimeFaction(None)
EndFunction

Function StopScene(Scene akScene) Global
	If akScene && akScene.IsPlaying()
		akScene.Stop()
		Int i = 0
		While akScene.IsPlaying() && i < 20
			Utility.Wait(0.1)
			i += 1
		EndWhile
	EndIf
EndFunction

; It stays tamed (calm, an ally) through the effect and is freed from Bend Will only once disabled,
; so it can't turn hostile or fly off mid-vanish.
Function Vanish(Actor akDragon, Bool abDelete, Sound akSound) Global
	If !akDragon
		Return
	EndIf
	akDragon.StopCombat()
	akDragon.StopCombatAlarm()
	If akDragon.Is3DLoaded() && !akDragon.IsDisabled()
		EffectShader fx = Game.GetFormFromFile(0x00CA89, "Dawnguard.esm") as EffectShader ; DLC1DragonUnSummonFXS
		If fx
			fx.Play(akDragon, 2.0)
		EndIf
		If akSound
			akSound.Play(Game.GetPlayer())
		EndIf
		Utility.Wait(1.5)
	EndIf
	; Recall also works from indoors or another worldspace: an unloaded dragon has no fade to wait for.
	akDragon.Disable(akDragon.Is3DLoaded())
	ReleaseFromTameQuest(akDragon)
	If abDelete
		akDragon.Delete()
	EndIf
EndFunction
