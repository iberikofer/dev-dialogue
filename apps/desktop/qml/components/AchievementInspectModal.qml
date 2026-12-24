import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DevDialogue.App

// Collectible Holographic Achievement Card Modal with cinematic unlock celebration:
//   1. Backdrop dims smoothly to deep focus with multi-color ambient glow.
//   2. Card rises from below as a matte-dark monochrome silhouette.
//   3. A rich, slow energy wave sweeps cleanly from bottom to VERY top (0% -> 106%),
//      colorizing the entire card, prism foil, and border first while the badge stays matte.
//   4. Brief anticipation pause -> Center badge IGNITES in vibrant tri-color with a pop & flash ring.
//   5. Massive 2-wave confetti + sparks burst, outer shockwave ring, spring pop,
//      then smooth jitter-free 3D cursor tilt (static hitbox) + centered checkmark description below.
Item {
    id: modal

    property var achievement: null
    property var returnTarget: null
    property bool celebrateOnOpen: false
    property bool closing: false
    property bool openingFromSlot: false
    property real cardBodyOpacity: 1.0
    property real flyProgress: 0.0
    property real flyStartX: 0.0
    property real flyStartY: 0.0
    property real flyStartSize: 142.0
    property real flyEndX: 0.0
    property real flyEndY: 0.0
    property real flyEndSize: 54.0
    readonly property bool open: achievement !== null
    readonly property bool animationLocked: open && (celebrationAnim.running || closing || openingFromSlot)
    signal closeRequested()

    // Internal animation state
    property real chargeProgress: 1.0     // 0.0 = gray/dark, 1.0 = fully colored card (sweeps past 1.0 to exit top!)
    property real badgeLight: 1.0         // 0.0 = matte gray badge, 1.0 = ignited vivid badge
    property real badgePop: 1.0           // spring pop scale on badge ignition
    property real badgeShakeX: 0.0        // micro-tremor during 80% -> 100% charge anticipation
    property real badgeShakeY: 0.0
    property real badgeShakeRot: 0.0
    property bool badgeCharging: false
    property real badgeRingProgress: 0.0  // 0..1 inner flash ring when badge ignites
    property real badgeRingAlpha: 0.0
    property real riseOffset: 0.0         // vertical rise from below (px)
    property real cardScale: 1.0          // spring pop scale
    property real shadowAlpha: 0.0        // stays 0 during unlock loading until card hits 100%!
    property real backdropAlpha: 0.0      // dimmed scrim opacity
    property real ringProgress: 0.0       // 0..1 outer shockwave expansion
    property real ringVisible: 0.0        // outer shockwave opacity
    property real descOpacity: 0.0        // bottom checkmark description reveal
    property real descOffset: 16.0        // bottom slide-up offset
    property bool interactiveReady: true  // cursor tilt activates once card settles
    property real waveTime: 0.0           // shimmer along the energy wave line

    // Normalized pointer coordinates in [-1, 1] with smooth distance falloff
    property real pointerNx: 0.0
    property real pointerNy: 0.0
    property real cursorLocalX: 140.0     // exact cursor X in holoCard coordinates for glare center
    property real cursorLocalY: 195.0     // exact cursor Y in holoCard coordinates for glare center
    property bool pointerActive: false

    // Smoothed tilt angles (degrees) — strictly limited tilt, never 360 spin
    property real tiltX: (interactiveReady && pointerActive) ? (-pointerNy * 12.5) : 0.0
    property real tiltY: (interactiveReady && pointerActive) ? (pointerNx * 12.5) : 0.0
    Behavior on tiltX { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
    Behavior on tiltY { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    onTiltXChanged: holoCanvas.requestPaint()
    onTiltYChanged: holoCanvas.requestPaint()
    onChargeProgressChanged: {
        // Progressive warm-up from 0% -> 100% right before the snappy badge ignition jump
        if (badgeCharging && holoCard.unlocked) {
            if (chargeProgress >= 0.0 && chargeProgress <= 1.02) {
                const t = Math.max(0.0, Math.min(1.0, chargeProgress))
                badgeLight = Math.pow(t, 1.55) * 0.26
            } else if (chargeProgress < 0.0) {
                badgeLight = 0.0
                badgeShakeX = 0.0
                badgeShakeY = 0.0
                badgeShakeRot = 0.0
            }
        }
        holoCanvas.requestPaint()
        waveCanvas.requestPaint()
    }
    onAchievementChanged: spotlightCanvas.requestPaint()

    // Helper: crisp rounded-rect path (Qt Quick Rectangle clip: true does NOT clip corners!)
    function roundRectPath(ctx, x, y, w, h, r) {
        const rr = Math.min(r, w / 2, h / 2)
        ctx.beginPath()
        ctx.moveTo(x + rr, y)
        ctx.lineTo(x + w - rr, y)
        ctx.quadraticCurveTo(x + w, y, x + w, y + rr)
        ctx.lineTo(x + w, y + h - rr)
        ctx.quadraticCurveTo(x + w, y + h, x + w - rr, y + h)
        ctx.lineTo(x + rr, y + h)
        ctx.quadraticCurveTo(x, y + h, x, y + h - rr)
        ctx.lineTo(x, y + rr)
        ctx.quadraticCurveTo(x, y, x + rr, y)
        ctx.closePath()
    }

    // Confetti & sparks particle engine
    property var particles: []
    property bool particlesRunning: false

    function openWithCelebration(ach) {
        if (!ach) return
        celebrateOnOpen = true
        if (typeof rootWindow !== "undefined") {
            rootWindow.inspectedAchievement = ach
        } else {
            achievement = ach
        }
    }

    function replayCelebration() {
        if (!achievement || achievement.unlocked !== true)
            return
        startCelebration()
    }

    function resetToHost() {
        const host = modal.ApplicationWindow.contentItem
            ? modal.ApplicationWindow.contentItem : modal.Window.contentItem
        if (host && modal.parent !== host)
            modal.parent = host
    }

    function appendConfettiWave(count, speedMin, speedMax, upwardBias, edgeFactor) {
        const cx = modal.width / 2
        const cy = modal.height / 2 - 42
        const c1 = holoCard.accent1
        const c2 = holoCard.accent2
        const palette = [
            c1.toString(),
            c2.toString(),
            "#f472b6",
            "#fbbf24",
            "#34d399",
            "#38bdf8",
            "#a78bfa",
            "#fb7185",
            "#22d3ee",
            "#fde047",
            "#ffffff"
        ]
        const list = particles.slice()
        for (let i = 0; i < count; i++) {
            const angle = (Math.PI * 2 * i) / count + (Math.random() - 0.5) * 0.38
            const speed = speedMin + Math.random() * (speedMax - speedMin)
            const edgeDist = (70 + Math.random() * 120) * edgeFactor
            const kind = i % 6
            const vx = Math.cos(angle) * speed * 1.38
            const vy = Math.sin(angle) * speed - (upwardBias + Math.random() * 210)
            list.push({
                x: cx + Math.cos(angle) * edgeDist * 0.95,
                y: cy + Math.sin(angle) * edgeDist * 0.88,
                vx: vx,
                vy: vy,
                size: (kind === 1 || kind === 4) ? (3.0 + Math.random() * 3.8) : (kind === 3 ? (12 + Math.random() * 10) : (6.5 + Math.random() * 8.0)),
                aspect: (kind === 1 || kind === 4) ? 1.0 : (kind === 3 ? 0.22 : (0.44 + Math.random() * 0.26)),
                rot: Math.random() * Math.PI * 2,
                vrot: (Math.random() - 0.5) * 18,
                color: palette[(i * 3 + Math.floor(Math.random() * palette.length)) % palette.length],
                shape: (kind === 1 || kind === 4) ? 1 : (kind === 2 ? 2 : 0), // 0=rect/streamer, 1=spark circle, 2=diamond
                life: 0.0,
                maxLife: 1.65 + Math.random() * 1.35
            })
        }
        particles = list
        particlesRunning = true
        confettiCanvas.requestPaint()
    }

    function spawnPrimaryConfetti() {
        appendConfettiWave(130, 340, 880, 190, 1.15)
    }

    function spawnSecondaryConfetti() {
        appendConfettiWave(85, 250, 720, 320, 0.85)
    }

    function startCelebration() {
        celebrationAnim.stop()
        inspectAnim.stop()
        closeFlyAnim.stop()
        closeFadeAnim.stop()
        openFlyAnim.stop()
        closing = false
        openingFromSlot = false
        cardBodyOpacity = 1.0
        flyProgress = 0.0
        if (typeof achievementsVM !== "undefined")
            achievementsVM.stopSounds()
        pointerActive = false
        pointerNx = 0.0
        pointerNy = 0.0
        interactiveReady = false
        particles = []
        particlesRunning = false
        confettiCanvas.requestPaint()

        chargeProgress = -0.02
        badgeCharging = true
        badgeLight = 0.0
        badgePop = 0.92
        badgeShakeX = 0.0
        badgeShakeY = 0.0
        badgeShakeRot = 0.0
        badgeRingProgress = 0.0
        badgeRingAlpha = 0.0
        riseOffset = -Math.max(460, modal.height / 2 + 260)
        cardScale = 0.84
        shadowAlpha = 0.0
        backdropAlpha = 0.0
        ringProgress = 0.0
        ringVisible = 0.0
        descOpacity = 0.0
        descOffset = 16.0
        holoCanvas.requestPaint()
        waveCanvas.requestPaint()
        celebrationAnim.restart()
    }

    function startInspect() {
        celebrationAnim.stop()
        inspectAnim.stop()
        closeFlyAnim.stop()
        closeFadeAnim.stop()
        openFlyAnim.stop()
        closing = false
        openingFromSlot = false
        flyProgress = 0.0
        pointerActive = false
        pointerNx = 0.0
        pointerNy = 0.0
        particles = []
        particlesRunning = false
        confettiCanvas.requestPaint()

        const isUnlocked = achievement && achievement.unlocked === true
        chargeProgress = isUnlocked ? 1.0 : 0.0
        badgeCharging = false
        badgeLight = isUnlocked ? 1.0 : 0.0
        badgePop = 1.0
        badgeShakeX = 0.0
        badgeShakeY = 0.0
        badgeShakeRot = 0.0
        badgeRingProgress = 0.0
        badgeRingAlpha = 0.0
        ringProgress = 0.0
        ringVisible = 0.0
        descOpacity = 0.0
        descOffset = 10.0
        shadowAlpha = 0.0
        backdropAlpha = 0.0
        holoCanvas.requestPaint()
        waveCanvas.requestPaint()

        // Reverse fly animation: when clicked from My Achievements / All Achievements,
        // pop the badge straight out of its list slot and grow it into the card center!
        if (modal.returnTarget && modal.returnTarget.cx !== undefined && modal.returnTarget.cy !== undefined) {
            riseOffset = -34.0
            cardScale = 0.12
            cardBodyOpacity = 0.0
            interactiveReady = false
            modal.flyStartX = modal.returnTarget.cx
            modal.flyStartY = modal.returnTarget.cy
            modal.flyStartSize = modal.returnTarget.size > 0 ? modal.returnTarget.size : 52
            modal.flyEndX = modal.width / 2
            modal.flyEndY = modal.height / 2 - 48 - 34
            modal.flyEndSize = badge3d.size
            modal.openingFromSlot = true
            openFlyAnim.restart()
        } else {
            riseOffset = -60.0
            cardScale = 0.90
            cardBodyOpacity = 1.0
            interactiveReady = true
            inspectAnim.restart()
        }
    }

    function instantCloseAndNavigate(callback) {
        celebrationAnim.stop()
        inspectAnim.stop()
        closeFlyAnim.stop()
        closeFadeAnim.stop()
        openFlyAnim.stop()
        if (typeof achievementsVM !== "undefined")
            achievementsVM.stopSounds()
        particles = []
        particlesRunning = false
        confettiCanvas.requestPaint()
        closing = false
        openingFromSlot = false
        interactiveReady = false
        backdropAlpha = 0.0
        modal.closeRequested()
        if (typeof callback === "function")
            callback()
    }

    function closeModal() {
        if (modal.animationLocked || modal.closing)
            return
        celebrationAnim.stop()
        inspectAnim.stop()
        if (typeof achievementsVM !== "undefined")
            achievementsVM.stopSounds()
        particles = []
        particlesRunning = false
        confettiCanvas.requestPaint()

        modal.closing = true
        modal.interactiveReady = false
        modal.pointerActive = false
        modal.pointerNx = 0.0
        modal.pointerNy = 0.0

        if (modal.returnTarget && modal.returnTarget.cx !== undefined && modal.returnTarget.cy !== undefined) {
            modal.flyStartX = holoCard.x + holoCard.width / 2
            modal.flyStartY = holoCard.y + holoCard.height / 2 - 34
            modal.flyStartSize = badge3d.size
            modal.flyEndX = modal.returnTarget.cx
            modal.flyEndY = modal.returnTarget.cy
            modal.flyEndSize = modal.returnTarget.size > 0 ? modal.returnTarget.size : 52
            modal.flyProgress = 0.0
            closeFlyAnim.restart()
        } else {
            closeFadeAnim.restart()
        }
    }

    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    z: 1200
    visible: open || backdropAlpha > 0.01
    enabled: open

    onOpenChanged: {
        if (open) {
            resetToHost()
            forceActiveFocus()
            if (celebrateOnOpen && achievement && achievement.unlocked === true) {
                celebrateOnOpen = false
                startCelebration()
            } else {
                celebrateOnOpen = false
                startInspect()
            }
        } else {
            celebrationAnim.stop()
            inspectAnim.stop()
            particles = []
            particlesRunning = false
            backdropAlpha = 0.0
        }
    }

    Keys.priority: Keys.BeforeItem
    Keys.onEscapePressed: (event) => {
        event.accepted = true
        if (!modal.animationLocked)
            modal.closeModal()
    }
    Keys.onPressed: (event) => {
        if (modal.animationLocked)
            event.accepted = true
    }

    // Pre-warm canvases and bundled sound files quietly after startup so the VERY FIRST open has zero lag!
    Component.onCompleted: {
        Qt.callLater(() => {
            if (typeof achievementsVM !== "undefined")
                achievementsVM.warmUpSounds()
            holoCanvas.requestPaint()
            spotlightCanvas.requestPaint()
            confettiCanvas.requestPaint()
        })
    }

    // Frame ticker active only while confetti particles fly or the energy beam/badge charge runs
    Timer {
        interval: 16
        repeat: true
        running: modal.open && (modal.particlesRunning || (modal.badgeCharging && modal.chargeProgress > -0.02))
        onTriggered: {
            const dt = 0.016
            if (modal.badgeCharging && modal.chargeProgress > -0.02) {
                modal.waveTime += dt
                if (modal.chargeProgress < 1.13)
                    waveCanvas.requestPaint()
                // Progressive trembling ramps smoothly from 0% to 100% and holds at peak for the final 0.5s!
                if (modal.chargeProgress >= 0.0) {
                    const t = Math.max(0.0, Math.min(1.0, modal.chargeProgress))
                    const intensity = Math.pow(t, 1.45)
                    const amp = 0.25 + intensity * 2.35
                    modal.badgeShakeX = Math.sin(modal.waveTime * 68.0) * amp
                    modal.badgeShakeY = Math.cos(modal.waveTime * 86.0) * amp * 0.78
                    modal.badgeShakeRot = Math.sin(modal.waveTime * 56.0) * (0.20 + intensity * 2.20)
                }
            }
            if (modal.particlesRunning) {
                const next = []
                for (let i = 0; i < modal.particles.length; i++) {
                    const p = modal.particles[i]
                    p.life += dt
                    if (p.life < p.maxLife) {
                        p.x += p.vx * dt
                        p.y += p.vy * dt
                        p.vx *= 0.985
                        p.vy = p.vy * 0.984 + 470 * dt
                        p.rot += p.vrot * dt
                        next.push(p)
                    }
                }
                modal.particles = next
                if (next.length === 0) {
                    modal.particlesRunning = false
                }
                confettiCanvas.requestPaint()
            }
        }
    }

    // ------------------------------------------------------------------ Celebration Sequence
    SequentialAnimation {
        id: celebrationAnim

        // Phase 1: Dim screen + matte-dark card drops swiftly from off-screen ABOVE to center
        ParallelAnimation {
            NumberAnimation { target: modal; property: "backdropAlpha"; to: 0.85; duration: 240; easing.type: Easing.OutCubic }
            NumberAnimation { target: modal; property: "riseOffset"; to: 0; duration: 360; easing.type: Easing.OutCubic }
            NumberAnimation { target: modal; property: "cardScale"; from: 0.84; to: 0.96; duration: 360; easing.type: Easing.OutCubic }
        }

        // Phase 2: Play rising charge sound + slow energy wave sweeping past the top edge
        ScriptAction {
            script: {
                if (typeof achievementsVM !== "undefined")
                    achievementsVM.playLoadingSound()
            }
        }
        // Phase 2A: Wave 0.2s faster (reaches 100% at 1.75s)
        NumberAnimation {
            target: modal
            property: "chargeProgress"
            from: -0.02
            to: 1.0
            duration: 1750
            easing.type: Easing.InOutSine
        }
        // Phase 2B: Wave exits cleanly off-card over 0.35s so total emblem time stays EXACTLY 2.5s!
        NumberAnimation {
            target: modal
            property: "chargeProgress"
            from: 1.0
            to: 1.16
            duration: 350
            easing.type: Easing.Linear
        }

        // Phase 3: Stop tremor right before the ignition jump + brief tension pause
        ScriptAction {
            script: {
                modal.badgeCharging = false
                modal.badgeShakeX = 0.0
                modal.badgeShakeY = 0.0
                modal.badgeShakeRot = 0.0
            }
        }
        PauseAnimation { duration: 60 }

        // Phase 4: Center emblem IGNITES snappy (~0.28s right before card burst!)
        ParallelAnimation {
            NumberAnimation { target: modal; property: "badgeLight"; to: 1.0; duration: 260; easing.type: Easing.OutCubic }
            SequentialAnimation {
                NumberAnimation { target: modal; property: "badgePop"; to: 1.22; duration: 120; easing.type: Easing.OutCubic }
                NumberAnimation { target: modal; property: "badgePop"; to: 1.0; duration: 200; easing.type: Easing.OutBack }
            }
            NumberAnimation { target: modal; property: "badgeRingProgress"; from: 0.0; to: 1.0; duration: 320; easing.type: Easing.OutCubic }
            SequentialAnimation {
                NumberAnimation { target: modal; property: "badgeRingAlpha"; from: 0.0; to: 0.9; duration: 50 }
                NumberAnimation { target: modal; property: "badgeRingAlpha"; to: 0.0; duration: 270; easing.type: Easing.OutCubic }
            }
        }

        // Phase 5: BURST! Trigger pre-opened confetti pop sound slightly ahead (40ms) so audio hits
        // on the exact same frame as the visual confetti explosion!
        ScriptAction {
            script: {
                if (typeof achievementsVM !== "undefined")
                    achievementsVM.playConfettiPopSound()
            }
        }
        PauseAnimation { duration: 40 }
        ScriptAction {
            script: {
                modal.spawnPrimaryConfetti()
            }
        }
        ParallelAnimation {
            NumberAnimation { target: modal; property: "shadowAlpha"; to: 0.62; duration: 360; easing.type: Easing.OutCubic }
            SequentialAnimation {
                NumberAnimation { target: modal; property: "cardScale"; to: 1.13; duration: 150; easing.type: Easing.OutCubic }
                NumberAnimation { target: modal; property: "cardScale"; to: 1.0; duration: 440; easing.type: Easing.OutBack }
            }
            NumberAnimation { target: modal; property: "ringProgress"; from: 0.0; to: 1.0; duration: 760; easing.type: Easing.OutCubic }
            SequentialAnimation {
                NumberAnimation { target: modal; property: "ringVisible"; from: 0.0; to: 0.90; duration: 80 }
                NumberAnimation { target: modal; property: "ringVisible"; to: 0.0; duration: 680; easing.type: Easing.OutCubic }
            }
            SequentialAnimation {
                PauseAnimation { duration: 180 }
                ScriptAction { script: modal.spawnSecondaryConfetti() }
            }
        }

        // Phase 6: Enable jitter-free 3D cursor tilt + reveal centered description with checkmark
        ScriptAction {
            script: {
                modal.interactiveReady = true
                holoCanvas.requestPaint()
            }
        }
        ParallelAnimation {
            NumberAnimation { target: modal; property: "descOpacity"; to: 1.0; duration: 300; easing.type: Easing.OutCubic }
            NumberAnimation { target: modal; property: "descOffset"; from: 16; to: 0; duration: 340; easing.type: Easing.OutCubic }
        }
    }

    // Reverse open animation: emblem leaps out of its list slot, card bursts OUT rapidly while
    // arriving, and cursor tilt activates immediately as the card pops into place!
    ParallelAnimation {
        id: openFlyAnim
        NumberAnimation { target: modal; property: "backdropAlpha"; to: 0.80; duration: 240; easing.type: Easing.OutCubic }
        NumberAnimation { target: modal; property: "flyProgress"; from: 0.0; to: 1.0; duration: 220; easing.type: Easing.OutCubic }
        SequentialAnimation {
            PauseAnimation { duration: 110 }
            ParallelAnimation {
                NumberAnimation { target: modal; property: "cardBodyOpacity"; to: 1.0; duration: 95; easing.type: Easing.OutCubic }
                NumberAnimation { target: modal; property: "cardScale"; from: 0.12; to: 1.0; duration: 150; easing.type: Easing.OutBack }
                NumberAnimation { target: modal; property: "riseOffset"; from: -34; to: 0; duration: 140; easing.type: Easing.OutCubic }
                NumberAnimation { target: modal; property: "shadowAlpha"; to: 0.62; duration: 180; easing.type: Easing.OutCubic }
            }
            ScriptAction {
                script: {
                    modal.interactiveReady = true
                    holoCanvas.requestPaint()
                }
            }
        }
        SequentialAnimation {
            PauseAnimation { duration: 165 }
            ParallelAnimation {
                NumberAnimation { target: modal; property: "descOpacity"; to: 1.0; duration: 170; easing.type: Easing.OutCubic }
                NumberAnimation { target: modal; property: "descOffset"; from: 10; to: 0; duration: 170; easing.type: Easing.OutCubic }
            }
        }
        onStopped: {
            if (modal.openingFromSlot) {
                modal.openingFromSlot = false
                modal.interactiveReady = true
                holoCanvas.requestPaint()
            }
        }
    }

    ParallelAnimation {
        id: inspectAnim
        NumberAnimation { target: modal; property: "backdropAlpha"; to: 0.80; duration: 240; easing.type: Easing.OutCubic }
        NumberAnimation { target: modal; property: "riseOffset"; from: -60; to: 0; duration: 320; easing.type: Easing.OutCubic }
        NumberAnimation { target: modal; property: "cardScale"; from: 0.90; to: 1.0; duration: 320; easing.type: Easing.OutBack }
        NumberAnimation { target: modal; property: "shadowAlpha"; to: 0.62; duration: 260; easing.type: Easing.OutCubic }
        NumberAnimation { target: modal; property: "descOpacity"; to: 1.0; duration: 260; easing.type: Easing.OutCubic }
        NumberAnimation { target: modal; property: "descOffset"; from: 10; to: 0; duration: 280; easing.type: Easing.OutCubic }
    }

    // Fast snap close: card rapidly collapses straight INTO the emblem -> emblem flies back to its list slot!
    SequentialAnimation {
        id: closeFlyAnim
        ParallelAnimation {
            NumberAnimation { target: modal; property: "descOpacity"; to: 0.0; duration: 75; easing.type: Easing.InCubic }
            NumberAnimation { target: modal; property: "shadowAlpha"; to: 0.0; duration: 90; easing.type: Easing.InCubic }
            NumberAnimation { target: modal; property: "cardScale"; to: 0.12; duration: 115; easing.type: Easing.InCubic }
            NumberAnimation { target: modal; property: "riseOffset"; to: -34; duration: 115; easing.type: Easing.InCubic }
            NumberAnimation { target: modal; property: "cardBodyOpacity"; to: 0.0; duration: 115; easing.type: Easing.InCubic }
        }
        ParallelAnimation {
            NumberAnimation { target: modal; property: "backdropAlpha"; to: 0.0; duration: 290; easing.type: Easing.OutCubic }
            NumberAnimation { target: modal; property: "flyProgress"; from: 0.0; to: 1.0; duration: 310; easing.type: Easing.InOutCubic }
        }
        onStopped: {
            if (modal.closing) {
                modal.closing = false
                modal.celebrateOnOpen = false
                modal.closeRequested()
            }
        }
    }

    // Smooth fallback close when opened without a source badge slot (e.g. toast/banner)
    ParallelAnimation {
        id: closeFadeAnim
        NumberAnimation { target: modal; property: "cardBodyOpacity"; to: 0.0; duration: 220; easing.type: Easing.InCubic }
        NumberAnimation { target: modal; property: "cardScale"; to: 0.80; duration: 240; easing.type: Easing.InCubic }
        NumberAnimation { target: modal; property: "riseOffset"; to: -50; duration: 240; easing.type: Easing.InCubic }
        NumberAnimation { target: modal; property: "descOpacity"; to: 0.0; duration: 160; easing.type: Easing.InCubic }
        NumberAnimation { target: modal; property: "shadowAlpha"; to: 0.0; duration: 180; easing.type: Easing.InCubic }
        NumberAnimation { target: modal; property: "backdropAlpha"; to: 0.0; duration: 260; easing.type: Easing.OutCubic }
        onStopped: {
            if (modal.closing) {
                modal.closing = false
                modal.celebrateOnOpen = false
                modal.closeRequested()
            }
        }
    }

    // ------------------------------------------------------------------ Backdrop
    Rectangle {
        id: backdrop
        anchors.fill: parent
        color: "#03050a"
        opacity: modal.backdropAlpha
    }

    // Multi-color radial spotlight glow behind card
    Canvas {
        id: spotlightCanvas
        anchors.fill: parent
        opacity: modal.backdropAlpha * (0.28 + 0.72 * Math.max(0.0, Math.min(1.0, modal.chargeProgress)))
        visible: modal.open && holoCard.unlocked
        onPaint: {
            const ctx = getContext("2d")
            const w = width
            const h = height
            if (w <= 0 || h <= 0) return
            ctx.reset()
            const cx = w / 2
            const cy = h / 2 - 42
            const c1 = holoCard.accent1
            const c2 = holoCard.accent2
            const maxR = Math.min(w, h) * 0.46

            const g1 = ctx.createRadialGradient(cx - 50, cy - 40, 12, cx - 50, cy - 40, maxR)
            g1.addColorStop(0.0, Qt.rgba(c1.r, c1.g, c1.b, 0.34).toString())
            g1.addColorStop(1.0, "rgba(0,0,0,0)")
            ctx.fillStyle = g1
            ctx.fillRect(0, 0, w, h)

            const g2 = ctx.createRadialGradient(cx + 60, cy + 50, 10, cx + 60, cy + 50, maxR * 0.9)
            g2.addColorStop(0.0, Qt.rgba(c2.r, c2.g, c2.b, 0.28).toString())
            g2.addColorStop(1.0, "rgba(0,0,0,0)")
            ctx.fillStyle = g2
            ctx.fillRect(0, 0, w, h)
        }
        onVisibleChanged: if (visible) requestPaint()
        onWidthChanged: if (visible) requestPaint()
        onHeightChanged: if (visible) requestPaint()
    }

    // Full-screen input shield while the unlock celebration plays: swallows every click and wheel event.
    MouseArea {
        anchors.fill: parent
        z: 999
        visible: modal.animationLocked
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onPressed: (mouse) => { mouse.accepted = true }
        onClicked: (mouse) => { mouse.accepted = true }
        onWheel: (wheel) => { wheel.accepted = true }
    }

    // Backdrop click / wheel catcher closes the card (ignored while animationLocked)
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        onWheel: (wheel) => wheel.accepted = true
        onClicked: {
            if (!modal.animationLocked)
                modal.closeModal()
        }
    }

    // Expanding radial shockwave ring on burst
    Rectangle {
        anchors.centerIn: holoCard
        width: holoCard.width * (0.85 + modal.ringProgress * 1.50)
        height: holoCard.height * (0.85 + modal.ringProgress * 1.30)
        radius: 26 + modal.ringProgress * 92
        color: "transparent"
        border.width: Math.max(1, 5.5 * (1.0 - modal.ringProgress))
        border.color: holoCard.accent1
        opacity: modal.ringVisible
        visible: opacity > 0.01
    }

    // Natural, softly blurred perspective shadow (hidden during unlock loading until card hits 100%!)
    Item {
        width: holoCard.width
        height: holoCard.height
        x: holoCard.x - (modal.interactiveReady && modal.pointerActive ? modal.pointerNx * 22 : 0)
        y: holoCard.y + (modal.interactiveReady && modal.pointerActive ? (-modal.pointerNy * 22) : 16)
        opacity: modal.open ? modal.shadowAlpha : 0.0
        scale: modal.cardScale * 0.95
        visible: opacity > 0.01

        Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        Behavior on y { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

        transform: [
            Rotation {
                origin.x: holoCard.width / 2
                origin.y: holoCard.height / 2
                axis { x: 1; y: 0; z: 0 }
                angle: modal.tiltX * 0.85
            },
            Rotation {
                origin.x: holoCard.width / 2
                origin.y: holoCard.height / 2
                axis { x: 0; y: 1; z: 0 }
                angle: modal.tiltY * 0.85
            }
        ]

        SoftGlow {
            anchors.fill: parent
            color: "#000000"
            radius: holoCard.radius
            blur: 32
            offsetY: 0
            strength: 0.95
        }
    }

    // ------------------------------------------------------------------ Collectible Holographic Card (280 x 390)
    // NOTE: Transparent container so canvas-clipped rounded corners are razor crisp with ZERO square bleed.
    Item {
        id: holoCard

        readonly property bool unlocked: modal.achievement && modal.achievement.unlocked === true
        readonly property color accent1: unlocked && modal.achievement && modal.achievement.accentPrimary
            ? modal.achievement.accentPrimary : "#71717a"
        readonly property color accent2: unlocked && modal.achievement && modal.achievement.accentSecondary
            ? modal.achievement.accentSecondary : "#3f3f46"
        readonly property color accent3: unlocked
            ? Qt.rgba(
                Math.min(1, accent1.r * 0.55 + accent2.r * 0.45 + 0.18),
                Math.min(1, accent1.g * 0.25 + accent2.g * 0.35 + 0.05),
                Math.min(1, accent1.b * 0.45 + accent2.b * 0.55 + 0.22),
                1.0)
            : "#52525b"
        readonly property real colorFactor: unlocked ? Math.max(0.0, Math.min(1.0, modal.chargeProgress)) : 0.0
        readonly property real radius: 20

        width: 280
        height: 390
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: -48 + modal.riseOffset
        opacity: modal.open ? modal.cardBodyOpacity : 0.0
        scale: modal.cardScale
        smooth: true
        antialiasing: true
        // 2x supersampled mipmapped GPU layer + transparent outer bleed in holoCanvas
        // eliminates jagged stair-stepped edges ("драбинка") during 3D tilt!
        layer.enabled: true
        layer.smooth: true
        layer.mipmap: true
        layer.textureSize: Qt.size(holoCard.width * 2, holoCard.height * 2)

        Behavior on opacity { enabled: !modal.closing && !modal.openingFromSlot; NumberAnimation { duration: 160 } }

        transform: [
            Rotation {
                origin.x: holoCard.width / 2
                origin.y: holoCard.height / 2
                axis { x: 1; y: 0; z: 0 }
                angle: modal.tiltX
            },
            Rotation {
                origin.x: holoCard.width / 2
                origin.y: holoCard.height / 2
                axis { x: 0; y: 1; z: 0 }
                angle: modal.tiltY
            }
        ]

        // Procedural Holographic Foil & Specular Glare Layer (strictly clipped to rounded card path!)
        Canvas {
            id: holoCanvas
            anchors.fill: parent
            renderStrategy: Canvas.Cooperative

            onPaint: {
                const ctx = getContext("2d")
                const w = width
                const h = height
                const r = holoCard.radius
                if (w <= 0 || h <= 0) return
                ctx.reset()

                const unlocked = holoCard.unlocked
                const c1 = holoCard.accent1
                const c2 = holoCard.accent2
                const c3 = holoCard.accent3
                const nx = modal.tiltY / 16.0
                const ny = -modal.tiltX / 16.0
                // Slight overshoot so 100% fills even the very top rounded corners cleanly
                const fillTopY = (holoCard.colorFactor >= 0.995) ? -2 : (h * (1.0 - holoCard.colorFactor))

                ctx.save()
                modal.roundRectPath(ctx, 4, 4, w - 8, h - 8, r - 2)
                ctx.clip()

                // 1. Matte dark gray base across entire card (uncharged region)
                const grayGrad = ctx.createLinearGradient(0, 0, w, h)
                grayGrad.addColorStop(0.0, "#202027")
                grayGrad.addColorStop(0.5, "#111117")
                grayGrad.addColorStop(1.0, "#191922")
                ctx.fillStyle = grayGrad
                ctx.fillRect(0, 0, w, h)

                // 2. Vivid tri-color holographic region clipped below the rising energy wave line
                if (unlocked && holoCard.colorFactor > 0.004) {
                    ctx.save()
                    ctx.beginPath()
                    ctx.rect(0, fillTopY, w, h - fillTopY + 4)
                    ctx.clip()

                    const baseGrad = ctx.createLinearGradient(0, 0, w, h)
                    baseGrad.addColorStop(0.0, Qt.rgba(c1.r * 0.42, c1.g * 0.42, c1.b * 0.48, 1.0).toString())
                    baseGrad.addColorStop(0.45, Qt.rgba(c3.r * 0.24, c3.g * 0.22, c3.b * 0.34, 1.0).toString())
                    baseGrad.addColorStop(1.0, Qt.rgba(c2.r * 0.44, c2.g * 0.44, c2.b * 0.50, 1.0).toString())
                    ctx.fillStyle = baseGrad
                    ctx.fillRect(0, 0, w, h)

                    // Colored ambient corner orbs inside the foil for depth
                    const orb1 = ctx.createRadialGradient(w * 0.18, h * 0.16, 4, w * 0.18, h * 0.16, w * 0.65)
                    orb1.addColorStop(0.0, Qt.rgba(c1.r, c1.g, c1.b, 0.36).toString())
                    orb1.addColorStop(1.0, "rgba(0,0,0,0)")
                    ctx.fillStyle = orb1
                    ctx.fillRect(0, 0, w, h)

                    const orb2 = ctx.createRadialGradient(w * 0.85, h * 0.82, 4, w * 0.85, h * 0.82, w * 0.65)
                    orb2.addColorStop(0.0, Qt.rgba(c2.r, c2.g, c2.b, 0.34).toString())
                    orb2.addColorStop(1.0, "rgba(0,0,0,0)")
                    ctx.fillStyle = orb2
                    ctx.fillRect(0, 0, w, h)

                    // Richer rainbow prism holographic foil bands
                    const shift = nx * w * 0.55 + ny * h * 0.28
                    const holoGrad = ctx.createLinearGradient(
                        -w * 0.35 + shift, -h * 0.15,
                        w * 1.25 + shift, h * 1.05
                    )
                    const foilAlpha = modal.pointerActive ? 0.42 : 0.27
                    holoGrad.addColorStop(0.00, "rgba(255, 255, 255, 0.0)")
                    holoGrad.addColorStop(0.16, "rgba(244, 114, 182, " + foilAlpha + ")")
                    holoGrad.addColorStop(0.30, "rgba(250, 204, 21, " + (foilAlpha * 1.05) + ")")
                    holoGrad.addColorStop(0.46, "rgba(52, 211, 153, " + (foilAlpha * 1.1) + ")")
                    holoGrad.addColorStop(0.62, "rgba(56, 189, 248, " + (foilAlpha * 1.15) + ")")
                    holoGrad.addColorStop(0.76, "rgba(167, 139, 250, " + foilAlpha + ")")
                    holoGrad.addColorStop(0.90, "rgba(255, 255, 255, 0.0)")
                    ctx.fillStyle = holoGrad
                    ctx.fillRect(0, 0, w, h)

                    // Subtle diagonal prism scan-lines
                    ctx.strokeStyle = modal.pointerActive ? "rgba(255, 255, 255, 0.09)" : "rgba(255, 255, 255, 0.045)"
                    ctx.lineWidth = 1
                    const step = 12
                    const lineShift = ((nx + ny) * 24) % step
                    for (let pos = -h + lineShift; pos < w + h; pos += step) {
                        ctx.beginPath()
                        ctx.moveTo(pos, 0)
                        ctx.lineTo(pos - h * 0.45, h)
                        ctx.stroke()
                    }

                    // Foil sparkle specks
                    const pts = [
                        [0.18, 0.22], [0.82, 0.19], [0.25, 0.64], [0.76, 0.58],
                        [0.48, 0.14], [0.62, 0.72], [0.15, 0.44], [0.86, 0.39],
                        [0.32, 0.80], [0.72, 0.28]
                    ]
                    const gx = w * (0.5 + nx * 0.42)
                    const gy = h * (0.42 + ny * 0.38)
                    for (let i = 0; i < pts.length; i++) {
                        const sx = pts[i][0] * w + nx * (i % 2 === 0 ? 6 : -6)
                        const sy = pts[i][1] * h + ny * (i % 2 === 0 ? -5 : 5)
                        const dist = Math.hypot(sx - gx, sy - gy) / (w * 0.75)
                        const alpha = Math.max(0.14, 0.82 - dist * 0.52)
                        ctx.fillStyle = (i % 3 === 0)
                            ? "rgba(255, 255, 255, " + alpha + ")"
                            : Qt.rgba(c1.r, c1.g, c1.b, alpha * 0.9).toString()
                        ctx.beginPath()
                        ctx.arc(sx, sy, (i % 3 === 0) ? 2.1 : 1.3, 0, Math.PI * 2)
                        ctx.fill()
                    }

                    // Colored ROUNDED inner foil frame (no square corners!)
                    const rim = ctx.createLinearGradient(0, 0, w, h)
                    rim.addColorStop(0.0, Qt.rgba(c1.r, c1.g, c1.b, 0.95).toString())
                    rim.addColorStop(0.35, "rgba(255, 255, 255, 0.72)")
                    rim.addColorStop(0.68, Qt.rgba(c3.r, c3.g, c3.b, 0.90).toString())
                    rim.addColorStop(1.0, Qt.rgba(c2.r, c2.g, c2.b, 0.95).toString())
                    ctx.strokeStyle = rim
                    ctx.lineWidth = 2.6
                    modal.roundRectPath(ctx, 9, 9, w - 18, h - 18, r - 7)
                    ctx.stroke()

                    ctx.restore()
                }

                // 3. Monochrome ROUNDED inner frame for uncharged portion
                if (!unlocked || holoCard.colorFactor < 0.995) {
                    ctx.save()
                    ctx.beginPath()
                    ctx.rect(0, 0, w, fillTopY)
                    ctx.clip()
                    ctx.strokeStyle = "rgba(161, 161, 170, 0.28)"
                    ctx.lineWidth = 2.4
                    modal.roundRectPath(ctx, 9, 9, w - 18, h - 18, r - 7)
                    ctx.stroke()
                    ctx.restore()
                }

                // 4. Moving specular spotlight glare anchored directly to the exact cursor center
                if (modal.interactiveReady) {
                    const gx = modal.pointerActive ? modal.cursorLocalX : (w * 0.5)
                    const gy = modal.pointerActive ? modal.cursorLocalY : (h * 0.42)
                    const glare = ctx.createRadialGradient(gx, gy, 6, gx, gy, w * 0.72)
                    const glareStrength = unlocked
                        ? (modal.pointerActive ? 0.38 : 0.14)
                        : (modal.pointerActive ? 0.16 : 0.05)
                    glare.addColorStop(0.0, "rgba(255, 255, 255, " + glareStrength + ")")
                    glare.addColorStop(0.42, unlocked ? Qt.rgba(c2.r, c2.g, c2.b, glareStrength * 0.36).toString() : "rgba(255,255,255,0.03)")
                    glare.addColorStop(1.0, "rgba(255, 255, 255, 0.0)")
                    ctx.fillStyle = glare
                    ctx.fillRect(0, 0, w, h)
                }

                ctx.restore()

                // 5. Crisp ROUNDED outer border drawn inside the card perimeter (never square!)
                ctx.save()
                if (unlocked && holoCard.colorFactor > 0.01) {
                    const outGrad = ctx.createLinearGradient(0, 0, w, h)
                    outGrad.addColorStop(0.0, Qt.rgba(c1.r, c1.g, c1.b, 0.35 + 0.65 * holoCard.colorFactor).toString())
                    outGrad.addColorStop(0.5, Qt.rgba(c3.r, c3.g, c3.b, 0.30 + 0.60 * holoCard.colorFactor).toString())
                    outGrad.addColorStop(1.0, Qt.rgba(c2.r, c2.g, c2.b, 0.35 + 0.65 * holoCard.colorFactor).toString())
                    ctx.strokeStyle = outGrad
                } else {
                    ctx.strokeStyle = "rgba(113, 113, 122, 0.42)"
                }
                ctx.lineWidth = 2.2
                modal.roundRectPath(ctx, 4.5, 4.5, w - 9, h - 9, r - 2)
                ctx.stroke()
                ctx.restore()
            }
        }

        // Card contents: Centered emblem + Title + Status pill (ALWAYS above wave, glow & bubbles!)
        Item {
            z: 5
            anchors.fill: parent
            anchors.margins: 24

            // Inner ignition flash ring around the emblem
            Rectangle {
                anchors.centerIn: badge3d
                width: badge3d.width * (0.72 + modal.badgeRingProgress * 0.95)
                height: badge3d.height * (0.72 + modal.badgeRingProgress * 0.95)
                radius: width / 2
                color: "transparent"
                border.width: Math.max(1, 4.5 * (1.0 - modal.badgeRingProgress))
                border.color: holoCard.accent1
                opacity: modal.badgeRingAlpha
                visible: opacity > 0.01
            }

            AchievementBadge3D {
                id: badge3d
                visible: !((modal.closing || modal.openingFromSlot) && modal.returnTarget !== null)
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: -34
                scale: modal.badgePop
                rotation: modal.badgeShakeRot
                transform: Translate {
                    x: ((modal.interactiveReady && modal.pointerActive) ? modal.pointerNx * 8 : 0) + modal.badgeShakeX
                    y: ((modal.interactiveReady && modal.pointerActive) ? modal.pointerNy * 8 : 0) + modal.badgeShakeY
                    Behavior on x { enabled: !modal.badgeCharging; NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }
                    Behavior on y { enabled: !modal.badgeCharging; NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }
                }
                size: 142
                shape: modal.achievement ? (modal.achievement.shape || "trophy") : "trophy"
                primaryColor: holoCard.accent1
                secondaryColor: holoCard.accent2
                tertiaryColor: holoCard.accent3
                colorMix: modal.badgeLight
                glowStrength: holoCard.unlocked ? (0.48 * modal.badgeLight) : 0.0
                unlocked: holoCard.unlocked
            }

            // Minimal card footer: Title + date/status pill
            ColumnLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 6
                spacing: 10

                AppText {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: modal.achievement ? (modal.achievement.title || "") : ""
                    font.pixelSize: Typography.lg
                    font.weight: Typography.bold
                    color: (holoCard.unlocked && holoCard.colorFactor > 0.15) ? Theme.textPrimary : Theme.zinc400
                    wrapMode: Text.WordWrap
                }

                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    implicitWidth: statusText.implicitWidth + 24
                    implicitHeight: 24
                    radius: 12
                    // Date stays hidden until the rising energy wave reaches & passes this height!
                    opacity: holoCard.unlocked
                        ? Math.max(0.0, Math.min(1.0, (holoCard.colorFactor - 0.08) / 0.10))
                        : 1.0
                    color: (holoCard.unlocked && holoCard.colorFactor > 0.1)
                        ? Theme.alpha(Theme.emerald500, 0.20)
                        : Theme.alpha(Theme.zinc800, 0.78)
                    border.width: 1
                    border.color: (holoCard.unlocked && holoCard.colorFactor > 0.1)
                        ? Theme.alpha(Theme.emerald400, 0.55)
                        : Theme.alpha(Theme.zinc600, 0.45)

                    MonoText {
                        id: statusText
                        anchors.centerIn: parent
                        verticalAlignment: Text.AlignVCenter
                        text: holoCard.unlocked
                            ? (modal.achievement && modal.achievement.unlockedDateText !== ""
                                ? modal.achievement.unlockedDateText
                                : I18n.t("Отримано", "Unlocked"))
                            : I18n.t("Закрито", "Locked")
                        color: (holoCard.unlocked && holoCard.colorFactor > 0.1) ? Theme.emerald300 : Theme.zinc400
                        font.pixelSize: Typography.micro
                        font.weight: Typography.semibold
                    }
                }
            }
        }

        // Glowing rising energy frontier beam (renders BEHIND emblem/text!)
        Canvas {
            id: waveCanvas
            z: 2
            anchors.fill: parent
            visible: holoCard.unlocked && modal.badgeCharging && modal.chargeProgress > -0.02 && modal.chargeProgress < 1.13
            opacity: Math.max(0.0, Math.min(1.0, (1.12 - modal.chargeProgress) / 0.14))
            renderStrategy: Canvas.Cooperative
            onPaint: {
                const ctx = getContext("2d")
                const w = width
                const h = height
                if (w <= 0 || h <= 0) return
                ctx.reset()
                if (!modal.badgeCharging || modal.chargeProgress >= 1.13)
                    return

                const y = h * (1.0 - modal.chargeProgress)
                const c1 = holoCard.accent1
                const c2 = holoCard.accent2
                const c3 = holoCard.accent3
                // Staggered fade-in within the EXISTING wave timing (particles unchanged!):
                //   1) Sparks/bubbles appear first  (-0.02 -> 0.03)
                //   2) Thick glow band blooms next  ( 0.01 -> 0.09)
                //   3) Wavy crest line enters last  ( 0.05 -> 0.14)
                const p = modal.chargeProgress
                const sparksAlpha = Math.max(0.0, Math.min(1.0, (p + 0.02) / 0.05))
                const glowAlpha   = Math.max(0.0, Math.min(1.0, (p - 0.01) / 0.08))
                const crestAlpha  = Math.max(0.0, Math.min(1.0, (p - 0.05) / 0.09))

                ctx.save()
                modal.roundRectPath(ctx, 4, 4, w - 8, h - 8, holoCard.radius - 2)
                ctx.clip()

                // Thick luminous multi-color aura band riding the wave (120px tall)
                if (glowAlpha > 0.01) {
                    const band = ctx.createLinearGradient(0, y - 68, 0, y + 52)
                    band.addColorStop(0.0, "rgba(255,255,255,0)")
                    band.addColorStop(0.42, Qt.rgba(c1.r, c1.g, c1.b, 0.52 * glowAlpha).toString())
                    band.addColorStop(0.55, "rgba(255,255,255," + (0.95 * glowAlpha) + ")")
                    band.addColorStop(0.72, Qt.rgba(c3.r, c3.g, c3.b, 0.40 * glowAlpha).toString())
                    band.addColorStop(0.88, Qt.rgba(c2.r, c2.g, c2.b, 0.24 * glowAlpha).toString())
                    band.addColorStop(1.0, "rgba(0,0,0,0)")
                    ctx.fillStyle = band
                    ctx.fillRect(0, y - 68, w, 120)
                }

                // Crisp wavy energy crest line
                if (crestAlpha > 0.01) {
                    ctx.beginPath()
                    for (let x = 0; x <= w; x += 4) {
                        const waveY = y + Math.sin(x * 0.045 + modal.waveTime * 15.0) * 3.5
                        if (x === 0) ctx.moveTo(x, waveY)
                        else ctx.lineTo(x, waveY)
                    }
                    ctx.strokeStyle = "rgba(255, 255, 255, " + (0.96 * crestAlpha) + ")"
                    ctx.lineWidth = 2.8
                    ctx.stroke()
                }

                // Same 9 glowing sparks riding higher ahead of the frontier (fade in FIRST!)
                if (sparksAlpha > 0.01) {
                    for (let i = 0; i < 9; i++) {
                        const sx = ((i * 41 + modal.waveTime * 95) % w)
                        const sy = y + Math.sin(sx * 0.06 + modal.waveTime * 12) * 5.5 - 14 - (i % 3) * 9
                        ctx.fillStyle = (i % 2 === 0)
                            ? "rgba(255, 255, 255, " + (0.95 * sparksAlpha) + ")"
                            : Qt.rgba(c1.r, c1.g, c1.b, 0.95 * sparksAlpha).toString()
                        ctx.beginPath()
                        ctx.arc(sx, sy, (i % 2 === 0) ? 2.4 : 1.6, 0, Math.PI * 2)
                        ctx.fill()
                    }
                }

                ctx.restore()
            }
        }
    }

    // Passive HoverHandler across the entire modal with smooth distance falloff:
    // near the card tilt is full strength; as the cursor moves farther away,
    // card movement smoothly fades to 0 instead of snapping off abruptly!
    HoverHandler {
        id: spotlightHover
        blocking: false
        onPointChanged: {
            if (!modal.interactiveReady || !hovered || !point || !point.position) return
            const cx = modal.width / 2
            const cy = modal.height / 2 - 48
            const dx = point.position.x - cx
            const dy = point.position.y - cy
            const dist = Math.hypot(dx, dy)

            // Smoothstep radial attenuation from card perimeter across the full window
            const innerR = Math.max(holoCard.width, holoCard.height) * 0.62
            const outerR = Math.max(modal.width, modal.height) * 0.68
            const rawFalloff = (dist <= innerR)
                ? 1.0
                : Math.max(0.0, 1.0 - (dist - innerR) / Math.max(1, outerR - innerR))
            const smoothFalloff = rawFalloff * rawFalloff * (3.0 - 2.0 * rawFalloff)

            // Non-linear response curve: much gentler near the center, expressive near edges
            const refR = Math.max(holoCard.width * 0.58, holoCard.height * 0.48)
            const linearNx = Math.max(-1.0, Math.min(1.0, dx / Math.max(1, refR)))
            const linearNy = Math.max(-1.0, Math.min(1.0, dy / Math.max(1, refR)))
            const curvedNx = Math.sign(linearNx) * Math.pow(Math.abs(linearNx), 1.65)
            const curvedNy = Math.sign(linearNy) * Math.pow(Math.abs(linearNy), 1.65)

            modal.pointerActive = smoothFalloff > 0.005
            modal.pointerNx = curvedNx * smoothFalloff
            modal.pointerNy = curvedNy * smoothFalloff
            modal.cursorLocalX = point.position.x - holoCard.x
            modal.cursorLocalY = point.position.y - holoCard.y
            holoCanvas.requestPaint()
        }
        onHoveredChanged: {
            if (!hovered && modal.pointerActive) {
                modal.pointerActive = false
                modal.pointerNx = 0.0
                modal.pointerNy = 0.0
                holoCanvas.requestPaint()
            }
        }
    }

    // Swallow clicks inside the resting card rectangle so clicking the card doesn't close it
    MouseArea {
        id: cardHitbox
        width: holoCard.width
        height: holoCard.height
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: -48
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton
        onClicked: (mouse) => { mouse.accepted = true }
    }

    // ------------------------------------------------------------------ Centered Description & Checkmark Footer
    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: holoCard.bottom
        anchors.topMargin: 38 + modal.descOffset
        spacing: 10
        opacity: modal.descOpacity
        visible: opacity > 0.01

        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: Math.min(modal.width - 48, descInner.implicitWidth + 30)
            implicitHeight: Math.max(44, descInner.implicitHeight + 18)
            radius: Theme.radiusMd
            color: Theme.alpha("#1f2432", 0.85)
            border.width: 1
            border.color: holoCard.unlocked
                ? Theme.alpha(Theme.emerald400, 0.45)
                : Theme.alpha(Theme.zinc600, 0.45)

            RowLayout {
                id: descInner
                anchors.centerIn: parent
                spacing: 10

                Rectangle {
                    Layout.alignment: Qt.AlignVCenter
                    implicitWidth: 24
                    implicitHeight: 24
                    radius: 12
                    color: holoCard.unlocked
                        ? Theme.alpha(Theme.emerald500, 0.24)
                        : Theme.alpha(Theme.zinc800, 0.85)
                    border.width: 1
                    border.color: holoCard.unlocked
                        ? Theme.alpha(Theme.emerald400, 0.70)
                        : Theme.alpha(Theme.zinc600, 0.5)

                    Icon {
                        anchors.centerIn: parent
                        name: holoCard.unlocked ? "check" : "lock"
                        size: 13
                        color: holoCard.unlocked ? Theme.emerald300 : Theme.zinc400
                    }
                }

                AppText {
                    Layout.alignment: Qt.AlignVCenter
                    Layout.maximumWidth: 340
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: Text.AlignHCenter
                    text: modal.achievement ? (modal.achievement.description || "") : ""
                    color: Theme.zinc100
                    font.pixelSize: Typography.xs
                    wrapMode: Text.WordWrap
                }
            }
        }

        ColumnLayout {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 18
            spacing: 0

            RowLayout {
                id: navLinksRow
                Layout.alignment: Qt.AlignHCenter
                spacing: 8

                TactileButton {
                    variant: "ghost"
                    iconLeft: "medal"
                    iconSize: 12
                    text: I18n.t("Мої досягнення", "My achievements")
                    fontSize: Typography.tiny
                    implicitHeight: 26
                    enabled: !modal.animationLocked
                    onClicked: modal.instantCloseAndNavigate(() => {
                        if (typeof rootWindow !== "undefined")
                            rootWindow.openProfileTab(4)
                    })
                }

                Rectangle {
                    width: 1
                    height: 14
                    color: Theme.borderStrong
                    opacity: 0.6
                }

                TactileButton {
                    variant: "ghost"
                    iconLeft: "layout-dashboard"
                    iconSize: 12
                    text: I18n.t("Усі досягнення", "All achievements")
                    fontSize: Typography.tiny
                    implicitHeight: 26
                    enabled: !modal.animationLocked
                    onClicked: modal.instantCloseAndNavigate(() => {
                        if (typeof rootWindow !== "undefined")
                            rootWindow.openLeaderboardTab("achievements")
                    })
                }
            }

            TactileButton {
                Layout.fillWidth: true
                Layout.topMargin: 8
                visible: holoCard.unlocked
                variant: "secondary"
                iconLeft: "sparkles"
                iconSize: 13
                text: I18n.t("Повторити анімацію", "Replay animation")
                fontSize: Typography.tiny
                implicitHeight: 30
                onClicked: modal.replayCelebration()
            }

            AppText {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 10
                text: I18n.t("Esc або клік поза карткою", "Esc or click outside")
                color: Theme.zinc500
                font.pixelSize: Typography.tiny
            }
        }
    }

    // Flying badge used for BOTH open (list -> card center) and close (card center -> list)!
    AchievementBadge3D {
        id: flyingBadge
        visible: (modal.closing || modal.openingFromSlot) && modal.returnTarget !== null
        z: 60
        readonly property real p: modal.flyProgress
        readonly property real arcLift: -Math.sin(p * Math.PI) * 34
        readonly property real cx: modal.flyStartX + (modal.flyEndX - modal.flyStartX) * p
        readonly property real cy: modal.flyStartY + (modal.flyEndY - modal.flyStartY) * p + arcLift
        size: Math.max(24, Math.round(modal.flyStartSize + (modal.flyEndSize - modal.flyStartSize) * p))
        x: cx - width / 2
        y: cy - height / 2
        shape: modal.achievement ? (modal.achievement.shape || "trophy") : "trophy"
        primaryColor: holoCard.accent1
        secondaryColor: holoCard.accent2
        tertiaryColor: holoCard.accent3
        unlocked: holoCard.unlocked
    }

    // ------------------------------------------------------------------ Full-screen 2-Wave Confetti & Sparks Canvas
    Canvas {
        id: confettiCanvas
        anchors.fill: parent
        visible: modal.particlesRunning
        z: 50
        renderStrategy: Canvas.Cooperative

        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const list = modal.particles
            if (!list || list.length === 0) return

            for (let i = 0; i < list.length; i++) {
                const p = list[i]
                const t = p.life / p.maxLife
                const alpha = Math.max(0.0, 1.0 - t * t)
                ctx.save()
                ctx.globalAlpha = alpha
                ctx.translate(p.x, p.y)
                ctx.rotate(p.rot)
                ctx.fillStyle = p.color

                if (p.shape === 1) {
                    // Glowing round spark
                    ctx.beginPath()
                    ctx.arc(0, 0, p.size, 0, Math.PI * 2)
                    ctx.fill()
                } else if (p.shape === 2) {
                    // Diamond flake
                    const s = p.size
                    ctx.beginPath()
                    ctx.moveTo(0, -s)
                    ctx.lineTo(s * 0.65, 0)
                    ctx.lineTo(0, s)
                    ctx.lineTo(-s * 0.65, 0)
                    ctx.closePath()
                    ctx.fill()
                } else {
                    // Tumbling confetti rectangle / streamer
                    const w = p.size
                    const h = p.size * p.aspect
                    ctx.fillRect(-w / 2, -h / 2, w, h)
                }
                ctx.restore()
            }
        }
    }
}
