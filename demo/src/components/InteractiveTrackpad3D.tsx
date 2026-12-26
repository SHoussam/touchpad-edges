import { useEffect, useRef, useState } from 'react'
import * as THREE from 'three'
import {
  SpeakerHigh,
  SpeakerSlash,
  Sun,
  Play,
  Pause,
  SlidersHorizontal,
  ArrowCounterClockwise,
  HandPointing,
} from '@phosphor-icons/react'
import { buildTrackpadRig, createAnodizedTexture, createStudioEnv } from './trackpadGeometry'

type ActiveZone = 'idle' | 'center' | 'right_edge' | 'left_edge' | 'top_left' | 'top_right'

interface ZoneToggles {
  rightEdge: boolean
  leftEdge: boolean
  topLeft: boolean
  topRight: boolean
}

interface OsdState {
  kind: 'volume' | 'brightness' | 'play' | 'pause' | 'mute' | 'unmute'
  value: number
  label: string
  visible: boolean
}

export function InteractiveTrackpad3D() {
  const mountRef = useRef<HTMLDivElement>(null)

  const [volume, setVolume] = useState(68)
  const [brightness, setBrightness] = useState(78)
  const [muted, setMuted] = useState(false)
  const [playing, setPlaying] = useState(true)
  const [activeZone, setActiveZone] = useState<ActiveZone>('idle')
  const [toggles, setToggles] = useState<ZoneToggles>({
    rightEdge: true,
    leftEdge: true,
    topLeft: true,
    topRight: true,
  })
  const [osd, setOsd] = useState<OsdState>({
    kind: 'volume',
    value: 68,
    label: 'Volume',
    visible: false,
  })
  const [hasInteracted, setHasInteracted] = useState(false)

  // Live mutable refs so the 60fps Three.js loop never triggers React re-renders per frame
  const stateRef = useRef({
    volume: 68,
    brightness: 78,
    muted: false,
    playing: true,
    toggles: { rightEdge: true, leftEdge: true, topLeft: true, topRight: true },
    activeZone: 'idle' as ActiveZone,
    pointerNdcX: 0,
    pointerNdcY: 0,
    padDip: 0,
    rippleAge: 99,
    rippleX: 0,
    rippleZ: 0,
    cornerFlashLeft: 0,
    cornerFlashRight: 0,
  })

  const osdTimerRef = useRef<number | null>(null)

  const triggerOsd = (kind: OsdState['kind'], value: number, label: string) => {
    setOsd({ kind, value, label, visible: true })
    if (osdTimerRef.current) window.clearTimeout(osdTimerRef.current)
    osdTimerRef.current = window.setTimeout(() => {
      setOsd((prev) => ({ ...prev, visible: false }))
    }, 1500)
  }

  // Sync toggle changes into ref
  useEffect(() => {
    stateRef.current.toggles = toggles
  }, [toggles])

  useEffect(() => {
    const container = mountRef.current
    if (!container) return

    const scene = new THREE.Scene()

    const camera = new THREE.PerspectiveCamera(
      34,
      container.clientWidth / Math.max(container.clientHeight, 1),
      0.1,
      50
    )
    camera.position.set(0, 5.2, 4.95)
    camera.lookAt(0, 0, 0.15)

    const renderer = new THREE.WebGLRenderer({
      antialias: true,
      alpha: true,
      powerPreference: 'high-performance',
    })
    renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2))
    renderer.setSize(container.clientWidth, container.clientHeight)
    renderer.toneMapping = THREE.ACESFilmicToneMapping
    renderer.toneMappingExposure = 1.15
    container.appendChild(renderer.domElement)

    const envTex = createStudioEnv(renderer)
    scene.environment = envTex

    // Studio key, fill, and reactive ambient lighting
    const ambient = new THREE.AmbientLight(0xdbeafe, 0.45)
    scene.add(ambient)

    const keyLight = new THREE.DirectionalLight(0xf8fafc, 1.9)
    keyLight.position.set(3.5, 7, 4.5)
    scene.add(keyLight)

    const rimLight = new THREE.DirectionalLight(0x38bdf8, 1.1)
    rimLight.position.set(-5, 3, -4)
    scene.add(rimLight)

    const roughTex = createAnodizedTexture(256, 20)
    const rig = buildTrackpadRig(roughTex)
    scene.add(rig.root)

    // Raycasting helpers for exact 3D surface hit testing
    const raycaster = new THREE.Raycaster()
    const pointer = new THREE.Vector2()

    let isDragging = false
    let dragMode: 'none' | 'right_edge' | 'left_edge' | 'center' | 'pending_tl' | 'pending_tr' = 'none'
    let dragStartTime = 0
    let dragStartLocalX = 0
    let dragStartLocalZ = 0

    const classifyLocalHit = (lx: number, lz: number): ActiveZone => {
      const halfW = rig.padWidth / 2
      const halfH = rig.padHeight / 2
      const nx = (lx + halfW) / rig.padWidth // 0 = left, 1 = right
      const ny = (lz + halfH) / rig.padHeight // 0 = top, 1 = bottom
      const t = stateRef.current.toggles

      if (t.topLeft && nx <= 0.175 && ny <= 0.27) return 'top_left'
      if (t.topRight && nx >= 0.825 && ny <= 0.27) return 'top_right'
      if (t.leftEdge && nx <= 0.145) return 'left_edge'
      if (t.rightEdge && nx >= 0.855) return 'right_edge'
      return 'center'
    }

    const zToPercent = (lz: number, minPct: number) => {
      const halfH = rig.padHeight / 2
      const ny = (lz + halfH) / rig.padHeight // 0 top -> 1 bottom
      const margin = 0.08
      const norm = 1 - (ny - margin) / (1 - margin * 2)
      const clamped = Math.max(0, Math.min(1, norm))
      return Math.max(minPct, Math.min(100, Math.round(clamped * 100)))
    }

    const hitPad = (clientX: number, clientY: number) => {
      const rect = renderer.domElement.getBoundingClientRect()
      pointer.x = ((clientX - rect.left) / rect.width) * 2 - 1
      pointer.y = -((clientY - rect.top) / rect.height) * 2 + 1
      stateRef.current.pointerNdcX = pointer.x
      stateRef.current.pointerNdcY = pointer.y

      raycaster.setFromCamera(pointer, camera)
      const hits = raycaster.intersectObject(rig.glassMesh, false)
      if (hits.length === 0) return null
      const localPt = rig.padGroup.worldToLocal(hits[0].point.clone())
      return localPt
    }

    const applyVolume = (pct: number) => {
      stateRef.current.volume = pct
      if (pct > 0 && stateRef.current.muted) {
        stateRef.current.muted = false
        setMuted(false)
      }
      setVolume(pct)
      triggerOsd(pct === 0 ? 'mute' : 'volume', pct, pct === 0 ? 'Muted' : 'Volume')
    }

    const applyBrightness = (pct: number) => {
      stateRef.current.brightness = pct
      setBrightness(pct)
      triggerOsd('brightness', pct, 'Brightness')
    }

    const onPointerDown = (e: PointerEvent) => {
      const pt = hitPad(e.clientX, e.clientY)
      if (!pt) return
      setHasInteracted(true)
      renderer.domElement.setPointerCapture(e.pointerId)
      isDragging = true
      dragStartTime = performance.now()
      dragStartLocalX = pt.x
      dragStartLocalZ = pt.z

      const zone = classifyLocalHit(pt.x, pt.z)
      stateRef.current.activeZone = zone
      setActiveZone(zone)

      if (zone === 'right_edge') {
        dragMode = 'right_edge'
        applyVolume(zToPercent(pt.z, 0))
      } else if (zone === 'left_edge') {
        dragMode = 'left_edge'
        applyBrightness(zToPercent(pt.z, 1))
      } else if (zone === 'top_left') {
        dragMode = 'pending_tl'
      } else if (zone === 'top_right') {
        dragMode = 'pending_tr'
      } else {
        dragMode = 'center'
      }
    }

    const onPointerMove = (e: PointerEvent) => {
      const pt = hitPad(e.clientX, e.clientY)
      if (!pt) {
        if (!isDragging) {
          rig.cursorRingMat.opacity = 0
          if (stateRef.current.activeZone !== 'idle') {
            stateRef.current.activeZone = 'idle'
            setActiveZone('idle')
          }
        }
        return
      }

      rig.cursorRing.position.set(pt.x, 0.088, pt.z)
      rig.cursorRingMat.opacity = isDragging ? 0.92 : 0.42

      if (!isDragging) {
        const hoverZone = classifyLocalHit(pt.x, pt.z)
        if (hoverZone !== stateRef.current.activeZone) {
          stateRef.current.activeZone = hoverZone
          setActiveZone(hoverZone)
        }
        return
      }

      // Allow sliding straight down from top corners into volume/brightness rails
      if (dragMode === 'pending_tr' && stateRef.current.toggles.rightEdge) {
        if (Math.abs(pt.z - dragStartLocalZ) > 0.18) {
          dragMode = 'right_edge'
          stateRef.current.activeZone = 'right_edge'
          setActiveZone('right_edge')
        }
      } else if (dragMode === 'pending_tl' && stateRef.current.toggles.leftEdge) {
        if (Math.abs(pt.z - dragStartLocalZ) > 0.18) {
          dragMode = 'left_edge'
          stateRef.current.activeZone = 'left_edge'
          setActiveZone('left_edge')
        }
      }

      if (dragMode === 'right_edge') {
        applyVolume(zToPercent(pt.z, 0))
      } else if (dragMode === 'left_edge') {
        applyBrightness(zToPercent(pt.z, 1))
      }
    }

    const onPointerUp = (e: PointerEvent) => {
      if (!isDragging) return
      isDragging = false
      if (renderer.domElement.hasPointerCapture(e.pointerId)) {
        renderer.domElement.releasePointerCapture(e.pointerId)
      }

      const pt = hitPad(e.clientX, e.clientY)
      const dur = performance.now() - dragStartTime
      const dist = pt ? Math.hypot(pt.x - dragStartLocalX, pt.z - dragStartLocalZ) : 0

      if (dur < 360 && dist < 0.35) {
        if (dragMode === 'pending_tl') {
          const next = !stateRef.current.playing
          stateRef.current.playing = next
          stateRef.current.padDip = 0.042
          stateRef.current.cornerFlashLeft = 1.0
          stateRef.current.rippleAge = 0
          stateRef.current.rippleX = dragStartLocalX
          stateRef.current.rippleZ = dragStartLocalZ
          setPlaying(next)
          triggerOsd(next ? 'play' : 'pause', stateRef.current.volume, next ? 'Playing' : 'Paused')
        } else if (dragMode === 'pending_tr') {
          const next = !stateRef.current.muted
          stateRef.current.muted = next
          stateRef.current.padDip = 0.042
          stateRef.current.cornerFlashRight = 1.0
          stateRef.current.rippleAge = 0
          stateRef.current.rippleX = dragStartLocalX
          stateRef.current.rippleZ = dragStartLocalZ
          setMuted(next)
          triggerOsd(
            next ? 'mute' : 'unmute',
            next ? 0 : stateRef.current.volume,
            next ? 'Muted' : 'Unmuted'
          )
        }
      }

      dragMode = 'none'
      stateRef.current.activeZone = 'idle'
      setActiveZone('idle')
    }

    const dom = renderer.domElement
    dom.style.touchAction = 'none'
    dom.addEventListener('pointerdown', onPointerDown)
    dom.addEventListener('pointermove', onPointerMove)
    dom.addEventListener('pointerup', onPointerUp)
    dom.addEventListener('pointercancel', onPointerUp)

    const onResize = () => {
      if (!container) return
      const w = container.clientWidth
      const h = Math.max(container.clientHeight, 1)
      camera.aspect = w / h
      camera.updateProjectionMatrix()
      renderer.setSize(w, h)
    }
    const resizeObs = new ResizeObserver(onResize)
    resizeObs.observe(container)

    let rafId = 0
    let lastTime = performance.now()
    let smoothVol = 0.68
    let smoothBright = 0.78

    const animate = (now: number) => {
      rafId = requestAnimationFrame(animate)
      const dt = Math.min((now - lastTime) / 1000, 0.05)
      lastTime = now

      const s = stateRef.current

      // Smooth 3D tilt following pointer (subtle physical weight)
      const targetRotY = s.pointerNdcX * 0.14
      const targetRotX = 0.04 - s.pointerNdcY * 0.08
      rig.root.rotation.y += (targetRotY - rig.root.rotation.y) * Math.min(1, dt * 5)
      rig.root.rotation.x += (targetRotX - rig.root.rotation.x) * Math.min(1, dt * 5)

      // Haptic physical press dip spring recovery
      s.padDip *= Math.pow(0.001, dt)
      rig.padGroup.position.y = -s.padDip

      // Smooth optical bar fills
      const volFrac = s.muted ? 0.001 : Math.max(0.001, s.volume / 100)
      const brightFrac = Math.max(0.01, s.brightness / 100)
      smoothVol += (volFrac - smoothVol) * Math.min(1, dt * 16)
      smoothBright += (brightFrac - smoothBright) * Math.min(1, dt * 16)

      rig.rightFill.visible = s.toggles.rightEdge
      rig.leftFill.visible = s.toggles.leftEdge
      rig.rightFill.scale.z = smoothVol
      rig.leftFill.scale.z = smoothBright

      rig.rightTrackMat.opacity = s.toggles.rightEdge
        ? s.activeZone === 'right_edge'
          ? 0.42
          : 0.15
        : 0.03
      rig.leftTrackMat.opacity = s.toggles.leftEdge
        ? s.activeZone === 'left_edge'
          ? 0.42
          : 0.15
        : 0.03

      // Corner highlight & flash decay
      s.cornerFlashLeft = Math.max(0, s.cornerFlashLeft - dt * 2.8)
      s.cornerFlashRight = Math.max(0, s.cornerFlashRight - dt * 2.8)

      rig.topLeftCornerMat.opacity = s.toggles.topLeft
        ? (s.activeZone === 'top_left' ? 0.36 : 0.12) + s.cornerFlashLeft * 0.55
        : 0.02
      rig.topRightCornerMat.opacity = s.toggles.topRight
        ? (s.activeZone === 'top_right' ? 0.36 : 0.12) + s.cornerFlashRight * 0.55
        : 0.02

      // Live studio lighting reacts directly to the Left Edge Brightness slider
      const bFactor = 0.28 + smoothBright * 1.15
      keyLight.intensity = 1.65 * bFactor
      ambient.intensity = 0.32 * bFactor
      rig.leftEdgeGlowLight.intensity = s.toggles.leftEdge ? 0.3 + smoothBright * 1.3 : 0.05
      rig.rightEdgeGlowLight.intensity = s.toggles.rightEdge
        ? s.muted
          ? 0.08
          : 0.3 + smoothVol * 1.3
        : 0.05

      // Expanding tap ripple ring
      if (s.rippleAge < 0.45) {
        s.rippleAge += dt
        const p = s.rippleAge / 0.45
        rig.rippleMesh.position.set(s.rippleX, 0.087, s.rippleZ)
        rig.rippleMesh.scale.setScalar(1 + p * 2.8)
        rig.rippleMat.opacity = (1 - p) * 0.7
      } else {
        rig.rippleMat.opacity = 0
      }

      renderer.render(scene, camera)
    }

    rafId = requestAnimationFrame(animate)

    return () => {
      cancelAnimationFrame(rafId)
      resizeObs.disconnect()
      dom.removeEventListener('pointerdown', onPointerDown)
      dom.removeEventListener('pointermove', onPointerMove)
      dom.removeEventListener('pointerup', onPointerUp)
      dom.removeEventListener('pointercancel', onPointerUp)
      if (osdTimerRef.current) window.clearTimeout(osdTimerRef.current)
      envTex.dispose()
      roughTex.dispose()
      renderer.dispose()
      if (dom.parentNode === container) container.removeChild(dom)
    }
  }, [])

  const resetDemo = () => {
    stateRef.current.volume = 68
    stateRef.current.brightness = 78
    stateRef.current.muted = false
    stateRef.current.playing = true
    setVolume(68)
    setBrightness(78)
    setMuted(false)
    setPlaying(true)
    setToggles({ rightEdge: true, leftEdge: true, topLeft: true, topRight: true })
  }

  const toggleZone = (key: keyof ZoneToggles) => {
    setToggles((prev) => ({ ...prev, [key]: !prev[key] }))
  }

  const zoneHint: Record<ActiveZone, string> = {
    idle: 'Drag the glowing left or right edge, or tap a top corner',
    center: 'Center area — normal cursor movement passes straight through',
    right_edge: `Right edge rail — Volume ${muted ? 'Muted' : `${volume}%`}`,
    left_edge: `Left edge rail — Brightness ${brightness}%`,
    top_left: `Top-left corner — Tap to ${playing ? 'Pause' : 'Play'} media`,
    top_right: `Top-right corner — Tap to ${muted ? 'Unmute' : 'Mute'} audio`,
  }

  return (
    <div className="grid grid-cols-1 lg:grid-cols-12 gap-6 items-stretch">
      {/* Main 3D WebGL Interactive Stage */}
      <div
        className="lg:col-span-8 relative rounded-2xl overflow-hidden border border-white/[0.08] bg-[#0B0D12] min-h-[430px] sm:min-h-[500px] lg:min-h-[560px] flex flex-col justify-between"
        style={{
          boxShadow: `inset 0 1px 0 rgba(255,255,255,0.08), 0 0 ${Math.round(30 + brightness * 0.7)}px rgba(56, 189, 248, ${(0.04 + (brightness / 100) * 0.1).toFixed(3)})`,
        }}
      >
        {/* Ambient brightness-reactive studio glow behind the 3D pad */}
        <div
          className="pointer-events-none absolute inset-0 transition-opacity duration-200"
          style={{
            opacity: 0.25 + (brightness / 100) * 0.75,
            background:
              'radial-gradient(65% 55% at 50% 42%, rgba(56,189,248,0.14) 0%, rgba(14,165,233,0.04) 48%, transparent 80%)',
          }}
        />

        {/* Top floating zone readout bar */}
        <div className="relative z-10 flex items-center justify-between px-5 pt-4 gap-3">
          <div className="flex items-center gap-2.5 text-sm text-[#C7CDD8]">
            <HandPointing size={18} className="text-[#38BDF8] shrink-0" />
            <span className="truncate">{zoneHint[activeZone]}</span>
          </div>
          <button
            type="button"
            onClick={resetDemo}
            className="btn-tactile shrink-0 inline-flex items-center gap-1.5 rounded-full border border-white/10 bg-white/[0.04] px-3 py-1.5 text-xs font-medium text-[#D1D6E0] hover:bg-white/[0.09] hover:text-white cursor-pointer"
          >
            <ArrowCounterClockwise size={14} />
            Reset
          </button>
        </div>

        {/* Three.js Canvas Mount */}
        <div
          ref={mountRef}
          className="relative z-10 flex-1 w-full cursor-crosshair select-none"
          aria-label="Interactive 3D trackpad simulator. Drag left edge for brightness, right edge for volume, tap top-left for play or pause, tap top-right to mute."
        />

        {/* Floating Live OSD Pill (mirrors the real desktop OSD feedback) */}
        <div
          className={`pointer-events-none absolute bottom-16 left-1/2 -translate-x-1/2 z-20 transition-all duration-200 ${
            osd.visible ? 'opacity-100 translate-y-0 scale-100' : 'opacity-0 translate-y-2 scale-95'
          }`}
        >
          <div className="glass-panel rounded-full px-5 py-2.5 flex items-center gap-3.5 min-w-[210px]">
            {osd.kind === 'brightness' && <Sun size={18} className="text-[#38BDF8] shrink-0" />}
            {osd.kind === 'volume' && <SpeakerHigh size={18} className="text-[#38BDF8] shrink-0" />}
            {osd.kind === 'mute' && <SpeakerSlash size={18} className="text-[#9298A4] shrink-0" />}
            {osd.kind === 'unmute' && <SpeakerHigh size={18} className="text-[#38BDF8] shrink-0" />}
            {osd.kind === 'play' && <Play size={18} weight="fill" className="text-[#38BDF8] shrink-0" />}
            {osd.kind === 'pause' && <Pause size={18} weight="fill" className="text-[#38BDF8] shrink-0" />}
            <div className="flex-1">
              <div className="flex items-center justify-between text-xs mb-1">
                <span className="font-medium text-white">{osd.label}</span>
                {(osd.kind === 'volume' || osd.kind === 'brightness' || osd.kind === 'unmute') && (
                  <span className="font-mono text-[#38BDF8]">{osd.value}%</span>
                )}
              </div>
              {(osd.kind === 'volume' || osd.kind === 'brightness' || osd.kind === 'mute' || osd.kind === 'unmute') && (
                <div className="h-1.5 w-32 rounded-full bg-white/10 overflow-hidden">
                  <div
                    className="h-full rounded-full bg-[#38BDF8] transition-all duration-75"
                    style={{ width: `${osd.value}%` }}
                  />
                </div>
              )}
            </div>
          </div>
        </div>

        {/* Bottom Subtle Zone Legend */}
        <div className="relative z-10 flex flex-wrap items-center justify-between gap-2 px-5 pb-4 text-xs text-[#88909E]">
          <span>Left rail: Brightness</span>
          <span>Top-left: Play / Pause</span>
          <span>Top-right: Mute</span>
          <span>Right rail: Volume</span>
        </div>

        {/* Gentle first-visit nudge */}
        {!hasInteracted && (
          <div className="pointer-events-none absolute top-14 left-1/2 -translate-x-1/2 z-20 rounded-full border border-[#38BDF8]/30 bg-[#0A131C]/85 px-3.5 py-1 text-xs text-[#BAE6FD]">
            Live 3D surface — drag an edge or tap a corner
          </div>
        )}
      </div>

      {/* Right Reactive Telemetry & Live Zone Controls Panel */}
      <div className="lg:col-span-4 flex flex-col gap-4">
        {/* Live Output Preview Card */}
        <div className="glass-panel rounded-2xl p-6 flex flex-col gap-5">
          <div className="flex items-center justify-between">
            <span className="text-sm font-medium text-white">Live Response</span>
            <span className="inline-flex items-center gap-1.5 text-xs text-[#38BDF8]">
              <span className="w-1.5 h-1.5 rounded-full bg-[#38BDF8]" />
              Interactive
            </span>
          </div>

          {/* Volume Readout */}
          <div className="space-y-2">
            <div className="flex items-center justify-between text-sm">
              <span className="inline-flex items-center gap-2 text-[#D1D6E0]">
                {muted ? (
                  <SpeakerSlash size={18} className="text-[#9298A4]" />
                ) : (
                  <SpeakerHigh size={18} className="text-[#38BDF8]" />
                )}
                Volume
              </span>
              <span className="font-mono text-sm text-white">
                {muted ? 'MUTED' : `${volume}%`}
              </span>
            </div>
            <div className="h-2 rounded-full bg-white/[0.07] overflow-hidden">
              <div
                className={`h-full rounded-full transition-all duration-75 ${
                  muted ? 'bg-[#5D6472]' : 'bg-[#38BDF8]'
                }`}
                style={{ width: `${muted ? 0 : volume}%` }}
              />
            </div>
          </div>

          {/* Brightness Readout */}
          <div className="space-y-2">
            <div className="flex items-center justify-between text-sm">
              <span className="inline-flex items-center gap-2 text-[#D1D6E0]">
                <Sun size={18} className="text-[#38BDF8]" />
                Screen Brightness
              </span>
              <span className="font-mono text-sm text-white">{brightness}%</span>
            </div>
            <div className="h-2 rounded-full bg-white/[0.07] overflow-hidden">
              <div
                className="h-full rounded-full bg-[#7DD3FC] transition-all duration-75"
                style={{ width: `${brightness}%` }}
              />
            </div>
          </div>

          {/* Media Now-Playing Mini Strip */}
          <div className="rounded-xl border border-white/[0.07] bg-white/[0.025] p-3.5 flex items-center justify-between gap-3">
            <div className="flex items-center gap-3 min-w-0">
              <div className="w-9 h-9 rounded-lg bg-[#38BDF8]/15 border border-[#38BDF8]/25 flex items-center justify-center shrink-0">
                {playing ? (
                  <Play size={16} weight="fill" className="text-[#38BDF8]" />
                ) : (
                  <Pause size={16} weight="fill" className="text-[#9298A4]" />
                )}
              </div>
              <div className="min-w-0">
                <p className="text-sm font-medium text-white truncate">Midnight Focus</p>
                <p className="text-xs text-[#88909E] truncate">
                  {playing ? 'Playing — tap top-left to pause' : 'Paused — tap top-left to resume'}
                </p>
              </div>
            </div>
            <div className="flex items-end gap-1 h-4 shrink-0 pr-1" aria-hidden="true">
              {[0, 140, 280, 90].map((delay, i) => (
                <span
                  key={i}
                  className={`w-1 rounded-full bg-[#38BDF8] h-full ${
                    playing && !muted ? 'eq-bar' : 'eq-bar-paused opacity-35'
                  }`}
                  style={{ animationDelay: `${delay}ms` }}
                />
              ))}
            </div>
          </div>
        </div>

        {/* Live Zone Toggles (mirrors real config.conf toggles cleanly) */}
        <div className="glass-panel rounded-2xl p-6 flex-1 flex flex-col justify-between gap-4">
          <div className="flex items-center gap-2 text-sm font-medium text-white">
            <SlidersHorizontal size={17} className="text-[#38BDF8]" />
            <span>Toggle Any Zone Live</span>
          </div>

          <div className="grid grid-cols-1 sm:grid-cols-2 lg:grid-cols-1 gap-2.5">
            {(
              [
                ['rightEdge', 'Right Edge', 'Volume 0–100%'],
                ['leftEdge', 'Left Edge', 'Brightness 1–100%'],
                ['topLeft', 'Top-Left Corner', 'Play / Pause'],
                ['topRight', 'Top-Right Corner', 'Mute Toggle'],
              ] as const
            ).map(([key, title, desc]) => {
              const on = toggles[key]
              return (
                <button
                  key={key}
                  type="button"
                  onClick={() => toggleZone(key)}
                  className={`btn-tactile w-full flex items-center justify-between rounded-xl border px-3.5 py-2.5 text-left cursor-pointer ${
                    on
                      ? 'border-white/12 bg-white/[0.04] hover:bg-white/[0.07]'
                      : 'border-white/[0.05] bg-transparent opacity-60 hover:opacity-85'
                  }`}
                >
                  <div>
                    <div className="text-sm font-medium text-white">{title}</div>
                    <div className="text-xs text-[#88909E]">{desc}</div>
                  </div>
                  <span
                    className={`w-9 h-5 rounded-full p-0.5 transition-colors flex items-center ${
                      on ? 'bg-[#38BDF8] justify-end' : 'bg-white/15 justify-start'
                    }`}
                  >
                    <span className="w-4 h-4 rounded-full bg-[#07080A]" />
                  </span>
                </button>
              )
            })}
          </div>
        </div>
      </div>
    </div>
  )
}
