import * as THREE from 'three'

/**
 * Generates a subtle procedural brushed/anodized micro-roughness texture
 * so the CNC aluminum deck and frosted glass read like real precision hardware.
 */
export function createAnodizedTexture(size = 256, contrast = 18): THREE.CanvasTexture {
  const canvas = document.createElement('canvas')
  canvas.width = size
  canvas.height = size
  const ctx = canvas.getContext('2d')!
  const img = ctx.createImageData(size, size)
  let seed = 4219
  const rand = () => {
    seed = (seed * 16807) % 2147483647
    return (seed - 1) / 2147483646
  }
  for (let i = 0; i < img.data.length; i += 4) {
    const base = 128 + Math.floor((rand() - 0.5) * contrast)
    img.data[i] = base
    img.data[i + 1] = base
    img.data[i + 2] = base
    img.data[i + 3] = 255
  }
  ctx.putImageData(img, 0, 0)
  const tex = new THREE.CanvasTexture(canvas)
  tex.wrapS = THREE.RepeatWrapping
  tex.wrapT = THREE.RepeatWrapping
  tex.repeat.set(4, 4)
  return tex
}

/**
 * Creates a rounded rectangle THREE.Shape centered at (0, 0).
 */
export function roundedRectShape(w: number, h: number, r: number): THREE.Shape {
  const x = -w / 2
  const y = -h / 2
  const shape = new THREE.Shape()
  shape.moveTo(x + r, y)
  shape.lineTo(x + w - r, y)
  shape.quadraticCurveTo(x + w, y, x + w, y + r)
  shape.lineTo(x + w, y + h - r)
  shape.quadraticCurveTo(x + w, y + h, x + w - r, y + h)
  shape.lineTo(x + r, y + h)
  shape.quadraticCurveTo(x, y + h, x, y + h - r)
  shape.lineTo(x, y + r)
  shape.quadraticCurveTo(x, y, x + r, y)
  return shape
}

/**
 * Builds a high-craft studio environment texture (soft overhead + side key lights)
 * using PMREMGenerator so metallic chamfers and frosted glass reflect realistic softboxes.
 */
export function createStudioEnv(renderer: THREE.WebGLRenderer): THREE.Texture {
  const pmrem = new THREE.PMREMGenerator(renderer)
  const envScene = new THREE.Scene()
  envScene.background = new THREE.Color(0x050608)

  const addPanel = (
    w: number,
    h: number,
    color: number,
    intensity: number,
    pos: [number, number, number],
    lookAt: [number, number, number] = [0, 0, 0]
  ) => {
    const geo = new THREE.PlaneGeometry(w, h)
    const mat = new THREE.MeshBasicMaterial({
      color: new THREE.Color(color).multiplyScalar(intensity),
      side: THREE.DoubleSide,
    })
    const mesh = new THREE.Mesh(geo, mat)
    mesh.position.set(...pos)
    mesh.lookAt(...lookAt)
    envScene.add(mesh)
  }

  // Natural silver-white overhead softbox (rich titanium reflections, no neon blue wash)
  addPanel(16, 8, 0xf8fafc, 1.85, [0, 9, 2])
  // Subtle cool-silver side fill right
  addPanel(10, 10, 0xe2e8f0, 1.15, [11, 4, -1])
  // Warm-neutral silver rim left for metallic depth
  addPanel(10, 10, 0xf1f5f9, 1.05, [-11, 4.5, 2])
  // Low front catchlight strip for chamfered bezel
  addPanel(18, 2.8, 0xcbd5e1, 0.85, [0, 1.8, 11])

  const rt = pmrem.fromScene(envScene, 0.04)
  pmrem.dispose()
  return rt.texture
}

export interface TrackpadRig {
  root: THREE.Group
  padGroup: THREE.Group
  glassMesh: THREE.Mesh
  rightFill: THREE.Mesh
  leftFill: THREE.Mesh
  rightTrackMat: THREE.MeshBasicMaterial
  leftTrackMat: THREE.MeshBasicMaterial
  topLeftCornerMat: THREE.MeshBasicMaterial
  topRightCornerMat: THREE.MeshBasicMaterial
  cursorRing: THREE.Mesh
  cursorRingMat: THREE.MeshBasicMaterial
  rippleMesh: THREE.Mesh
  rippleMat: THREE.MeshBasicMaterial
  rightEdgeGlowLight: THREE.PointLight
  leftEdgeGlowLight: THREE.PointLight
  padWidth: number
  padHeight: number
}

/**
 * Constructs the 3D anodized CNC aluminum laptop deck + precision satin-glass
 * trackpad matching the real 123.0 mm x 74.7 mm aspect ratio (1.646:1).
 */
export function buildTrackpadRig(roughnessMap: THREE.Texture): TrackpadRig {
  const root = new THREE.Group()
  const padWidth = 4.92 // ~123.0 mm scaled
  const padHeight = 2.988 // ~74.7 mm scaled

  // 1. Machined space-black aluminum palm rest slab
  const deckShape = roundedRectShape(7.6, 4.9, 0.36)
  const deckGeo = new THREE.ExtrudeGeometry(deckShape, {
    depth: 0.24,
    bevelEnabled: true,
    bevelThickness: 0.055,
    bevelSize: 0.055,
    bevelSegments: 5,
    curveSegments: 24,
  })
  deckGeo.rotateX(-Math.PI / 2)
  deckGeo.translate(0, -0.24, 0)

  const deckMat = new THREE.MeshPhysicalMaterial({
    color: new THREE.Color(0x2c313b),
    metalness: 0.78,
    roughness: 0.36,
    roughnessMap,
    clearcoat: 0.14,
    clearcoatRoughness: 0.48,
  })
  const deckMesh = new THREE.Mesh(deckGeo, deckMat)
  deckMesh.receiveShadow = true
  root.add(deckMesh)

  // Subtle recessed chamfer frame around the trackpad well
  const wellShape = roundedRectShape(padWidth + 0.14, padHeight + 0.14, 0.24)
  const wellGeo = new THREE.ShapeGeometry(wellShape, 24)
  wellGeo.rotateX(-Math.PI / 2)
  const wellMat = new THREE.MeshStandardMaterial({
    color: 0x050608,
    metalness: 0.6,
    roughness: 0.5,
  })
  const wellMesh = new THREE.Mesh(wellGeo, wellMat)
  wellMesh.position.y = 0.056
  root.add(wellMesh)

  // 2. Interactive glass pad group (dips subtly on corner tap / click)
  const padGroup = new THREE.Group()
  root.add(padGroup)

  const glassShape = roundedRectShape(padWidth, padHeight, 0.2)
  const glassGeo = new THREE.ExtrudeGeometry(glassShape, {
    depth: 0.045,
    bevelEnabled: true,
    bevelThickness: 0.015,
    bevelSize: 0.015,
    bevelSegments: 4,
    curveSegments: 24,
  })
  glassGeo.rotateX(-Math.PI / 2)
  glassGeo.translate(0, 0.018, 0)

  const glassMat = new THREE.MeshPhysicalMaterial({
    color: new THREE.Color(0x1f242e),
    metalness: 0.14,
    roughness: 0.24,
    roughnessMap,
    clearcoat: 0.88,
    clearcoatRoughness: 0.18,
    reflectivity: 0.9,
  })
  const glassMesh = new THREE.Mesh(glassGeo, glassMat)
  glassMesh.name = 'trackpad-glass'
  padGroup.add(glassMesh)

  // Thin milled metallic perimeter hairline around glass
  const perimeterPts = glassShape.getSpacedPoints(120)
  const perimeter3D = perimeterPts.map((p) => new THREE.Vector3(p.x, 0.08, -p.y))
  const perimeterGeo = new THREE.BufferGeometry().setFromPoints(perimeter3D)
  const perimeterMat = new THREE.LineBasicMaterial({
    color: 0xffffff,
    transparent: true,
    opacity: 0.14,
  })
  padGroup.add(new THREE.LineLoop(perimeterGeo, perimeterMat))

  // Surface Y plane just above the glass top (y = 0.082)
  const surfaceY = 0.082

  // Zone guide hairlines (matching exact 14% side strips & 17.5% x 27% corners)
  const sideW = padWidth * 0.14
  const cornerW = padWidth * 0.175
  const cornerH = padHeight * 0.27
  const railH = padHeight * 0.82

  const makeHairline = (x1: number, z1: number, x2: number, z2: number, opacity = 0.12) => {
    const geo = new THREE.BufferGeometry().setFromPoints([
      new THREE.Vector3(x1, surfaceY, z1),
      new THREE.Vector3(x2, surfaceY, z2),
    ])
    const mat = new THREE.LineBasicMaterial({ color: 0x38bdf8, transparent: true, opacity })
    return new THREE.Line(geo, mat)
  }

  // Subtle dashed-feel separator lines for left/right edge rails
  padGroup.add(makeHairline(-padWidth / 2 + sideW, -padHeight / 2 + cornerH, -padWidth / 2 + sideW, padHeight / 2 - 0.12, 0.14))
  padGroup.add(makeHairline(padWidth / 2 - sideW, -padHeight / 2 + cornerH, padWidth / 2 - sideW, padHeight / 2 - 0.12, 0.14))

  // 3. Left & Right Optical Slider Rails (base track + live luminous fill)
  const trackGeo = new THREE.PlaneGeometry(0.095, railH)
  trackGeo.rotateX(-Math.PI / 2)

  const leftTrackMat = new THREE.MeshBasicMaterial({
    color: 0x38bdf8,
    transparent: true,
    opacity: 0.16,
  })
  const leftTrack = new THREE.Mesh(trackGeo, leftTrackMat)
  leftTrack.position.set(-padWidth / 2 + sideW * 0.45, surfaceY, 0)
  padGroup.add(leftTrack)

  const rightTrackMat = new THREE.MeshBasicMaterial({
    color: 0x38bdf8,
    transparent: true,
    opacity: 0.16,
  })
  const rightTrack = new THREE.Mesh(trackGeo, rightTrackMat)
  rightTrack.position.set(padWidth / 2 - sideW * 0.45, surfaceY, 0)
  padGroup.add(rightTrack)

  // Live glowing fill bars anchored at the bottom of the rail
  const fillGeo = new THREE.PlaneGeometry(0.11, railH)
  fillGeo.rotateX(-Math.PI / 2)
  // Shift pivot to bottom edge (positive Z is bottom of trackpad)
  fillGeo.translate(0, 0, -railH / 2)

  const leftFillMat = new THREE.MeshBasicMaterial({
    color: 0x7dd3fc,
    transparent: true,
    opacity: 0.92,
  })
  const leftFill = new THREE.Mesh(fillGeo, leftFillMat)
  leftFill.position.set(-padWidth / 2 + sideW * 0.45, surfaceY + 0.002, railH / 2)
  padGroup.add(leftFill)

  const rightFillMat = new THREE.MeshBasicMaterial({
    color: 0x38bdf8,
    transparent: true,
    opacity: 0.95,
  })
  const rightFill = new THREE.Mesh(fillGeo, rightFillMat)
  rightFill.position.set(padWidth / 2 - sideW * 0.45, surfaceY + 0.002, railH / 2)
  padGroup.add(rightFill)

  // 4. Top-Left & Top-Right Hot Corner Luminous Pads
  const cornerShape = roundedRectShape(cornerW - 0.14, cornerH - 0.14, 0.11)
  const cornerGeo = new THREE.ShapeGeometry(cornerShape, 16)
  cornerGeo.rotateX(-Math.PI / 2)

  const topLeftCornerMat = new THREE.MeshBasicMaterial({
    color: 0x38bdf8,
    transparent: true,
    opacity: 0.14,
  })
  const topLeftCorner = new THREE.Mesh(cornerGeo, topLeftCornerMat)
  topLeftCorner.position.set(-padWidth / 2 + cornerW / 2 + 0.03, surfaceY + 0.001, -padHeight / 2 + cornerH / 2 + 0.03)
  padGroup.add(topLeftCorner)

  const topRightCornerMat = new THREE.MeshBasicMaterial({
    color: 0x38bdf8,
    transparent: true,
    opacity: 0.14,
  })
  const topRightCorner = new THREE.Mesh(cornerGeo, topRightCornerMat)
  topRightCorner.position.set(padWidth / 2 - cornerW / 2 - 0.03, surfaceY + 0.001, -padHeight / 2 + cornerH / 2 + 0.03)
  padGroup.add(topRightCorner)

  // 5. Interactive glass touch cursor ring + tap ripple
  const ringGeo = new THREE.RingGeometry(0.11, 0.155, 36)
  ringGeo.rotateX(-Math.PI / 2)
  const cursorRingMat = new THREE.MeshBasicMaterial({
    color: 0xe0f2fe,
    transparent: true,
    opacity: 0,
  })
  const cursorRing = new THREE.Mesh(ringGeo, cursorRingMat)
  cursorRing.position.set(0, surfaceY + 0.006, 0)
  padGroup.add(cursorRing)

  const rippleGeo = new THREE.RingGeometry(0.14, 0.21, 40)
  rippleGeo.rotateX(-Math.PI / 2)
  const rippleMat = new THREE.MeshBasicMaterial({
    color: 0x38bdf8,
    transparent: true,
    opacity: 0,
  })
  const rippleMesh = new THREE.Mesh(rippleGeo, rippleMat)
  rippleMesh.position.set(0, surfaceY + 0.005, 0)
  padGroup.add(rippleMesh)

  // 6. Localized subtle optical edge point lights (restrained sky-blue hairline glow)
  const rightEdgeGlowLight = new THREE.PointLight(0x38bdf8, 0.45, 2.4, 2)
  rightEdgeGlowLight.position.set(padWidth / 2 - 0.2, 0.35, 0)
  padGroup.add(rightEdgeGlowLight)

  const leftEdgeGlowLight = new THREE.PointLight(0x7dd3fc, 0.45, 2.4, 2)
  leftEdgeGlowLight.position.set(-padWidth / 2 + 0.2, 0.35, 0)
  padGroup.add(leftEdgeGlowLight)

  // Subtle decorative keyboard row silhouette at top of laptop deck (gives instant hardware scale)
  const keyMat = new THREE.MeshStandardMaterial({
    color: 0x0a0c10,
    metalness: 0.4,
    roughness: 0.65,
  })
  const keyGeo = new THREE.BoxGeometry(0.48, 0.04, 0.28)
  for (let i = -5; i <= 5; i++) {
    const key = new THREE.Mesh(keyGeo, keyMat)
    key.position.set(i * 0.58, 0.065, -2.05)
    root.add(key)
  }

  return {
    root,
    padGroup,
    glassMesh,
    rightFill,
    leftFill,
    rightTrackMat,
    leftTrackMat,
    topLeftCornerMat,
    topRightCornerMat,
    cursorRing,
    cursorRingMat,
    rippleMesh,
    rippleMat,
    rightEdgeGlowLight,
    leftEdgeGlowLight,
    padWidth,
    padHeight,
  }
}
