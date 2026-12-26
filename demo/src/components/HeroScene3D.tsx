import { useEffect, useRef } from 'react'
import * as THREE from 'three'
import { buildTrackpadRig, createAnodizedTexture, createStudioEnv } from './trackpadGeometry'

/**
 * Ambient sculpted 3D trackpad in the Hero right stage with smooth pointer parallax
 * and a gentle breathing optical edge-light animation, backed by our studio PNG render.
 */
export function HeroScene3D() {
  const mountRef = useRef<HTMLDivElement>(null)

  useEffect(() => {
    const container = mountRef.current
    if (!container) return

    const scene = new THREE.Scene()
    const camera = new THREE.PerspectiveCamera(
      31,
      container.clientWidth / Math.max(container.clientHeight, 1),
      0.1,
      50
    )
    camera.position.set(2.4, 4.1, 5.2)
    camera.lookAt(0, -0.05, 0)

    const renderer = new THREE.WebGLRenderer({
      antialias: true,
      alpha: true,
      powerPreference: 'high-performance',
    })
    renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2))
    renderer.setSize(container.clientWidth, container.clientHeight)
    renderer.toneMapping = THREE.ACESFilmicToneMapping
    renderer.toneMappingExposure = 1.2
    container.appendChild(renderer.domElement)

    const envTex = createStudioEnv(renderer)
    scene.environment = envTex

    scene.add(new THREE.AmbientLight(0xdbeafe, 0.45))

    const key = new THREE.DirectionalLight(0xf8fafc, 2.0)
    key.position.set(4, 7, 4)
    scene.add(key)

    const cyanRim = new THREE.DirectionalLight(0x38bdf8, 1.3)
    cyanRim.position.set(-5, 3.5, -3)
    scene.add(cyanRim)

    const roughTex = createAnodizedTexture(256, 18)
    const rig = buildTrackpadRig(roughTex)
    rig.root.rotation.set(0.08, -0.32, 0.02)
    scene.add(rig.root)

    let targetX = 0
    let targetY = 0
    const onPointerMove = (e: PointerEvent) => {
      targetX = (e.clientX / window.innerWidth - 0.5) * 2
      targetY = (e.clientY / window.innerHeight - 0.5) * 2
    }
    window.addEventListener('pointermove', onPointerMove, { passive: true })

    const resizeObs = new ResizeObserver(() => {
      if (!container) return
      const w = container.clientWidth
      const h = Math.max(container.clientHeight, 1)
      camera.aspect = w / h
      camera.updateProjectionMatrix()
      renderer.setSize(w, h)
    })
    resizeObs.observe(container)

    let rafId = 0
    const start = performance.now()
    const animate = (now: number) => {
      rafId = requestAnimationFrame(animate)
      const t = (now - start) / 1000

      // Gentle floating levitation + pointer-driven 3D sculpture tilt
      rig.root.position.y = Math.sin(t * 1.1) * 0.08
      const goalRotY = -0.28 + targetX * 0.22 + Math.sin(t * 0.55) * 0.05
      const goalRotX = 0.08 + targetY * 0.1 + Math.cos(t * 0.7) * 0.025
      rig.root.rotation.y += (goalRotY - rig.root.rotation.y) * 0.05
      rig.root.rotation.x += (goalRotX - rig.root.rotation.x) * 0.05

      // Calm breathing optical volume & brightness rails
      const volWave = 0.52 + Math.sin(t * 0.85) * 0.24
      const brightWave = 0.64 + Math.cos(t * 0.65) * 0.18
      rig.rightFill.scale.z = volWave
      rig.leftFill.scale.z = brightWave
      rig.rightEdgeGlowLight.intensity = 0.7 + volWave * 0.8
      rig.leftEdgeGlowLight.intensity = 0.7 + brightWave * 0.8
      rig.topLeftCornerMat.opacity = 0.14 + Math.max(0, Math.sin(t * 1.2)) * 0.16
      rig.topRightCornerMat.opacity = 0.14 + Math.max(0, Math.cos(t * 1.2)) * 0.16

      renderer.render(scene, camera)
    }
    rafId = requestAnimationFrame(animate)

    return () => {
      cancelAnimationFrame(rafId)
      resizeObs.disconnect()
      window.removeEventListener('pointermove', onPointerMove)
      envTex.dispose()
      roughTex.dispose()
      renderer.dispose()
      if (renderer.domElement.parentNode === container) {
        container.removeChild(renderer.domElement)
      }
    }
  }, [])

  return (
    <div className="relative w-full h-[360px] sm:h-[430px] lg:h-[520px] rounded-2xl overflow-hidden border border-white/[0.08] bg-[#090B0F]">
      {/* Bespoke studio 3D hardware render backdrop */}
      <img
        src="./images/hero-trackpad.png"
        alt="Precision dark glass trackpad with subtle cyan optical edge lighting"
        className="absolute inset-0 w-full h-full object-cover opacity-35 pointer-events-none select-none"
      />
      <div
        className="pointer-events-none absolute inset-0"
        style={{
          background:
            'radial-gradient(60% 55% at 55% 48%, rgba(56,189,248,0.14) 0%, rgba(7,8,10,0.45) 60%, rgba(7,8,10,0.92) 100%)',
        }}
      />
      <div ref={mountRef} className="relative z-10 w-full h-full" />
    </div>
  )
}
