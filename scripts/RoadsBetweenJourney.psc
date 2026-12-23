Scriptname RoadsBetweenJourney Native Hidden

; Only the live, confirmed trip has a ticket. Old latent stacks must never resume a journey after reload.
Bool Function Active(Int ticket) Global Native
Bool Function CanEngage(Int ticket) Global Native
Bool Function RideView(Int ticket, Int vehicle, Bool restore) Global Native
Float[] Function ParkedPoints(Int ticket, Int vehicle) Global Native
Bool Function BeginTimedRide(Int ticket, Int vehicle, ObjectReference anchor) Global Native
Function CompleteRoute(Int ticket, Int code) Global Native
Function MetGroup(Int ticket, Int code, Int[] refs, Float damage) Global Native
Function Visit(Int ticket, Int quest) Global Native

Bool Function AtPoint(ObjectReference p, Int worldId, Float tx, Float ty, Float tz) Global Native

Bool Function CanTravel(Actor p, Int vehicle = 0) Global
    If !p || p.IsDead() || p.IsInCombat() || p.IsBleedingOut() || p.IsInScene() || p.IsUnconscious()
        Return false
    EndIf
    If !Game.IsMovementControlsEnabled() || !Game.IsFastTravelControlsEnabled() || Game.IsVATSPlaybackActive()
        Return false
    EndIf
    If p.IsOverEncumbered() || p.IsOnMount() || p.IsInInterior()
        Return false
    EndIf
    If vehicle != 0
        Return p.GetSitState() == 3
    EndIf
    Return p.GetSitState() == 0
EndFunction

Bool Function AtDestination(Int ticket, Actor p, Int vehicle, Int worldId, Float tx, Float ty, Float tz) Global
    If vehicle != 0
        ; The vehicle mod parks beside the target. The game-thread check
        ; requires the arrival event, original vehicle, driver seat and area.
        Return CanEngage(ticket)
    EndIf
    Return AtPoint(p, worldId, tx, ty, tz)
EndFunction

Function PassMinutes(Int ticket, Int amount) Global
    If amount <= 0
        Return
    EndIf
    ; This runtime's Game.PassTime(1) advanced the calendar by 100 hours in
    ; an isolated COC test. Use the same fractional-hour path for all durations.
    ; Let the calendar process midnight before applying another half-day.
    GlobalVariable hour = Game.GetForm(0x38) as GlobalVariable
    If !hour
        Return
    EndIf
    While amount > 720 && Active(ticket)
        hour.Mod(12.0)
        amount -= 720
        Utility.Wait(0.05)
    EndWhile
    If Active(ticket)
        hour.Mod(amount / 60.0)
    EndIf
EndFunction

Bool Function SafeBase(ActorBase kind) Global
    Return kind && !kind.IsUnique() && !kind.IsEssential() && !kind.IsInvulnerable() && !kind.IsProtected()
EndFunction

; The faction state may have changed while the destination was loading.
; Read only. Never declare war on a faction or alter the player's membership.
Bool Function CanMeet(Actor p, Faction groupFaction, Bool hostile, Bool needsEnemy) Global
    If !groupFaction
        Return false
    EndIf
    Int reaction = groupFaction.GetFactionReaction(p)
    If !hostile
        Return reaction != 1 && !groupFaction.IsPlayerEnemy()
    EndIf
    If p.IsInFaction(groupFaction) || reaction > 1
        Return false
    EndIf
    If needsEnemy
        Return reaction == 1 || groupFaction.IsPlayerEnemy()
    EndIf
    Return true
EndFunction

Actor Function MakeMember(Int ticket, Actor p, Int worldId, Form markerType, ActorBase kind, Float x, Float y, Float z) Global
    If !Active(ticket) || p.IsInCombat()
        Return None
    EndIf
    ; A disabled actor can return to its original placement point on enable.
    ; Position a separate temporary marker first, then create the actor there.
    ObjectReference marker = p.PlaceAtMe(markerType, 1, false, false, true)
    If !marker
        Return None
    EndIf
    If Active(ticket)
        marker.MoveTo(p, x - p.GetPositionX(), y - p.GetPositionY(), z - p.GetPositionZ() + 8.0, false)
    EndIf
    Actor member
    If Active(ticket) && AtPoint(marker, worldId, x, y, z) && !p.IsInCombat()
        member = marker.PlaceAtMe(kind, 1, false, true, true) as Actor
    EndIf
    marker.Delete()
    If member && (!Active(ticket) || !AtPoint(member, worldId, x, y, z) || member.IsChild() || member.IsEssential() || member.IsPlayerTeammate())
        member.Delete()
        Return None
    EndIf
    Return member
EndFunction

Bool Function ValidMember(Actor member, Actor p, Bool hostile) Global
    If !member || member.IsDead()
        Return false
    EndIf
    Int reaction = member.GetFactionReaction(p)
    If hostile
        Return reaction < 2
    EndIf
    Return reaction != 1 && !member.IsHostileToActor(p)
EndFunction

Function Discard(Actor[] members) Global
    ; These references were created for this ticket only. A failed enable
    ; must also undo any previous enables, including on a late cancellation.
    Int idx = 0
    While idx < members.Length
        Actor member = members[idx]
        If member && member != Game.GetPlayer()
            If !member.IsDisabled()
                member.DisableNoWait(false)
            EndIf
            member.Delete()
        EndIf
        idx += 1
    EndWhile
EndFunction

Bool Function RoomFor(Actor[] members, Actor p, Bool hostile, Bool driving) Global
    Int idx = 0
    While idx < members.Length
        Actor member = members[idx]
        If !ValidMember(member, p, hostile) || !member.IsDisabled() || member == p
            Return false
        EndIf
        If member.GetFormID() == 0
            Return false
        EndIf
        If driving && p.GetDistance(member) < 280.0
            Return false
        EndIf
        Int prev = 0
        While prev < idx
            If members[prev] == member || members[prev].GetFormID() == member.GetFormID() || members[prev].GetDistance(member) < 180.0
                Return false
            EndIf
            prev += 1
        EndWhile
        idx += 1
    EndWhile
    Return true
EndFunction

; All members are staged disabled. Enable the last synchronously and check
; every reference before granting an opening hit or requesting combat.
Bool Function RevealGroup(Int ticket, Actor[] members, Actor p) Global
    Int idx = 0
    While idx < members.Length
        If !CanEngage(ticket) || p.IsDead()
            Return false
        EndIf
        If idx + 1 < members.Length
            members[idx].EnableNoWait(false)
        Else
            members[idx].Enable(false)
        EndIf
        idx += 1
    EndWhile
    idx = 0
    While idx < members.Length
        If !members[idx] || members[idx].IsDisabled() || members[idx].IsDead()
            Return false
        EndIf
        idx += 1
    EndWhile
    Return CanEngage(ticket) && !p.IsDead()
EndFunction

Function Meet(Int ticket, Actor p, Int worldId, Form originType, ActorBase[] kinds, Float[] points, Faction groupFaction, Bool hostile, Bool attack, Bool firstStrike, Bool needsEnemy, Int vehicle, Float tx, Float ty, Float tz) Global
    Int count = kinds.Length
    If vehicle != 0
        ; Parking can shift the car several metres. The count has already
        ; been decided, so require a clear point for every slot or skip all.
        points = ParkedPoints(ticket, vehicle)
        If !points || points.Length != count * 3 || !CanEngage(ticket)
            CompleteRoute(ticket, 6)
            Return
        EndIf
    EndIf
    Actor[] members = new Actor[count]
    Int[] refs = new Int[count]
    Int idx = 0
    While idx < count
        Int slot = idx * 3
        Actor placed = MakeMember(ticket, p, worldId, originType, kinds[idx], points[slot], points[slot + 1], points[slot + 2])
        If !placed
            Discard(members)
            If p.IsInCombat()
                CompleteRoute(ticket, 3)
            Else
                CompleteRoute(ticket, -4)
            EndIf
            Return
        EndIf
        members[idx] = placed
        refs[idx] = placed.GetFormID()
        idx += 1
    EndWhile
    Int polls = 0
    While Active(ticket) && (!CanEngage(ticket) || !p.Is3DLoaded()) && polls < 150
        Utility.Wait(0.10)
        polls += 1
    EndWhile
    If CanEngage(ticket)
        Utility.Wait(0.35)
    EndIf
    If !CanEngage(ticket) || !p.Is3DLoaded() || !AtDestination(ticket, p, vehicle, worldId, tx, ty, tz) || !CanTravel(p, vehicle)
        Discard(members)
        If p.IsInCombat()
            CompleteRoute(ticket, 3)
        Else
            CompleteRoute(ticket, 6)
        EndIf
        Return
    EndIf
    If !CanMeet(p, groupFaction, hostile, needsEnemy) || !RoomFor(members, p, hostile, vehicle != 0) || !CanEngage(ticket) || p.IsInCombat()
        Discard(members)
        CompleteRoute(ticket, 6)
        Return
    EndIf
    If !RevealGroup(ticket, members, p)
        Discard(members)
        CompleteRoute(ticket, -4)
        Return
    EndIf
    If !hostile && !attack
        MetGroup(ticket, 7, refs, 0.0)
        Return
    EndIf
    Actor leader = members[0]
    Float hit = 0.0
    ActorValue hp = Game.GetForm(0x2D4) as ActorValue
    If firstStrike && attack && hp && !leader.IsDead() && Active(ticket)
        Float before = leader.GetValue(hp)
        If before > 1.0
            leader.DamageValue(hp, before * 0.35)
            hit = before - leader.GetValue(hp)
        EndIf
    EndIf
    ; A miss still provokes the entire group. Never change faction relations.
    idx = 0
    While idx < count && Active(ticket) && !p.IsDead()
        If !members[idx].IsDead()
            members[idx].StartCombat(p, true)
        EndIf
        idx += 1
    EndWhile
    MetGroup(ticket, 2, refs, hit)
EndFunction

; MoveTo on the player leaves followers behind, unlike the engine's own fast travel.
; The engine list holds companions, Dogmeat and other followers currently following.
; Anyone told to wait or sent home is not in it and must stay where they are.
Function BringFollowers(Actor[] party, Actor p) Global
    If !party
        Return
    EndIf
    Int idx = 0
    While idx < party.Length
        Actor member = party[idx]
        If member && member != p && !member.IsDead() && !member.IsDisabled()
            ; The player's own spot is the only point here known to be walkable.
            ; An offset could put a follower inside a slope or a wall.
            member.MoveTo(p, 0.0, 0.0, 0.0, true)
        EndIf
        idx += 1
    EndWhile
EndFunction

Function CommitGroupRoute(Int ticket, Int worldId, Float tx, Float ty, Float tz, Int minutes, Int siteRef, Int[] actorIds, Float[] points, Int factionId, Bool hostile, Bool attack, Bool firstStrike, Bool needsEnemy, Int vehicle) Global
    If !Active(ticket)
        Return
    EndIf
    Actor p = Game.GetPlayer()
    If !CanTravel(p, vehicle) || !p.GetWorldSpace() || p.GetWorldSpace().GetFormID() != worldId
        CompleteRoute(ticket, -1)
        Return
    EndIf
    ActorBase[] kinds
    Faction groupFaction
    If factionId != 0
        groupFaction = Game.GetForm(factionId) as Faction
        If !actorIds || actorIds.Length < 1 || actorIds.Length > 5 || !points || points.Length != actorIds.Length * 3 || !CanMeet(p, groupFaction, hostile, needsEnemy)
            CompleteRoute(ticket, -5)
            Return
        EndIf
        Int count = actorIds.Length
        kinds = new ActorBase[count]
        Int idx = 0
        While idx < count
            ActorBase kind = Game.GetForm(actorIds[idx]) as ActorBase
            If !SafeBase(kind)
                CompleteRoute(ticket, -5)
                Return
            EndIf
            kinds[idx] = kind
            idx += 1
        EndWhile
    EndIf
    Form originType = Game.GetForm(0x3B)
    If !originType || !Active(ticket)
        CompleteRoute(ticket, -2)
        Return
    EndIf
    ; The engine must keep the destination reference resolvable even
    ; if the target grid is not loaded. All exit paths delete this marker.
    ObjectReference anchor = p.PlaceAtMe(originType, 1, vehicle != 0, false, true)
    If !anchor
        CompleteRoute(ticket, -2)
        Return
    EndIf
    ; SetAngle on the player starts another loading fade. Rotate only the
    ; temporary marker, then inherit its heading in the single MoveTo call.
    Bool faceGroup = factionId != 0
    If faceGroup
        Float dx = points[0] - tx
        Float dy = points[1] - ty
        Float distanceXY = Math.Sqrt(dx * dx + dy * dy)
        If distanceXY >= 1.0
            Float bearing = Math.Acos(Math.Max(-1.0, Math.Min(1.0, dy / distanceXY)))
            If dx < 0.0
                bearing = 360.0 - bearing
            EndIf
            anchor.SetAngle(0.0, 0.0, bearing)
        Else
            faceGroup = false
        EndIf
    EndIf
    Int attempt = 0
    Actor[] party
    If vehicle != 0
        ; Never move a seated player or their Havok body independently.
        ; Only the destination marker is moved. The engine and Fusion
        ; Vehicles own unseating, loading the destination and reboarding.
        If !Active(ticket)
            anchor.Delete()
            Return
        EndIf
        anchor.MoveTo(p, tx - p.GetPositionX(), ty - p.GetPositionY(), tz - p.GetPositionZ() + 8.0, false)
        If !AtPoint(anchor, worldId, tx, ty, tz)
            anchor.Delete()
            CompleteRoute(ticket, -8)
            Return
        EndIf
        ; Rebuild a distant vehicle in third person, then put the original
        ; driver back in first person. Do not override other camera states.
        Bool restoreView = RideView(ticket, vehicle, false)
        If restoreView
            Utility.Wait(0.10)
        EndIf
        If !CanTravel(p, vehicle) || !BeginTimedRide(ticket, vehicle, anchor)
            If restoreView
                RideView(ticket, vehicle, true)
            EndIf
            anchor.Delete()
            CompleteRoute(ticket, -5)
            Return
        EndIf
        Game.FastTravel(anchor)
        While Active(ticket) && !CanEngage(ticket) && attempt < 200
            Utility.Wait(0.10)
            attempt += 1
        EndWhile
        anchor.Delete()
        If restoreView && Active(ticket)
            RideView(ticket, vehicle, true)
        EndIf
        If !Active(ticket) || !CanEngage(ticket)
            CompleteRoute(ticket, -7)
            Return
        EndIf
    ElseIf Active(ticket) && !p.IsInCombat() && !p.IsDead()
        ; Read this before leaving. Followers can unload once the player is gone.
        ; Vehicle trips use the engine's fast travel, which handles followers itself.
        party = Game.GetPlayerFollowers()
        p.MoveTo(anchor, tx - anchor.GetPositionX(), ty - anchor.GetPositionY(), tz - anchor.GetPositionZ() + 8.0, faceGroup)
    EndIf
    If vehicle == 0
        anchor.Delete()
        While attempt < 24 && Active(ticket) && !AtPoint(p, worldId, tx, ty, tz)
            Utility.Wait(0.10)
            attempt += 1
        EndWhile
        ; Before time passes and before any group is staged, on every kind of stop.
        ; A late ticket does not matter here: the player has already been moved.
        If AtPoint(p, worldId, tx, ty, tz)
            BringFollowers(party, p)
        EndIf
        If !Active(ticket) || !AtPoint(p, worldId, tx, ty, tz)
            CompleteRoute(ticket, -3)
            Return
        EndIf
    EndIf
    PassMinutes(ticket, minutes)
    If !Active(ticket)
        Return
    EndIf
    If siteRef != 0
        ; Read-only observation. Let the original box, Story Manager and quest aliases
        ; decide whether anything should happen. Never call StartEncounter or re-arm it.
        RETriggerScript site = Game.GetForm(siteRef) as RETriggerScript
        Int checks = 0
        While site && !site.myQuest && checks < 12 && Active(ticket)
            Utility.Wait(0.25)
            checks += 1
        EndWhile
        If site && site.myQuest && site.myQuest.IsRunning() && Active(ticket)
            Visit(ticket, site.myQuest.GetFormID())
        Else
            Visit(ticket, 0)
        EndIf
        Return
    EndIf
    If factionId == 0
        CompleteRoute(ticket, 1)
        Return
    EndIf
    ; Stage the group disabled as soon as the exterior cell is attached.
    ; A MoveTo can resume while the game still has a loading fade. No one
    ; is enabled or allowed to fight until the main thread reports a clear view.
    Int polls = 0
    While Active(ticket) && (!p.Is3DLoaded() || !p.GetParentCell() || !p.GetParentCell().IsAttached()) && polls < 100
        Utility.Wait(0.10)
        polls += 1
    EndWhile
    If !Active(ticket) || polls >= 100 || p.IsDead() || !AtDestination(ticket, p, vehicle, worldId, tx, ty, tz)
        CompleteRoute(ticket, 6)
        Return
    EndIf
    If p.IsInCombat()
        CompleteRoute(ticket, 3)
        Return
    EndIf
    Meet(ticket, p, worldId, originType, kinds, points, groupFaction, hostile, attack, firstStrike, needsEnemy, vehicle, tx, ty, tz)
EndFunction
