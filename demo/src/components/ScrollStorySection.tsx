import { useEffect, useRef, useState } from 'react'
import { gsap } from 'gsap'
import { ScrollTrigger } from 'gsap/ScrollTrigger'
import {
  Sun,
  SpeakerHigh,
  SpeakerSlash,
  PlayPause,
  CheckCircle,
} from '@phosphor-icons/react'

gsap.registerPlugin(ScrollTrigger)

interface MomentItem {
  id: string
  zoneKey: 'left' | 'right' | 'topRight' | 'topLeft'
  zoneLabel: string
  icon: typeof Sun
  title: string
  shortLabel: string
  body: string
  image: string
  alt: string
  liveBadge: string
  highlights: string[]
}

const MOMENTS: MomentItem[] = [
  {
    id: 'moment-brightness',
    zoneKey: 'left',
    zoneLabel: 'Left Edge Rail',
    icon: Sun,
    title: 'Dim the room at midnight',
    shortLabel: 'Brightness',
    body: 'Glide down the left edge to drop screen glare smoothly to 1%. Never hunt for dark function keys again.',
    image: './images/desk-atmosphere.png',
    alt: 'Minimalist dark laptop workstation with balanced nocturnal screen illumination and glowing left brightness rail',
    liveBadge: 'Brightness · 34%',
    highlights: [
      'Floors safely at 1% so your display never goes pitch black',
      'Locks in after just 2 mm of vertical glide along the left border',
      'Works everywhere — fullscreen video, editors, or tiled desktops',
    ],
  },
  {
    id: 'moment-volume',
    zoneKey: 'right',
    zoneLabel: 'Right Edge Rail',
    icon: SpeakerHigh,
    title: 'Precision volume in one motion',
    shortLabel: 'Volume',
    body: 'The entire right edge maps 0 to 100%. Slide up for clarity or down for background focus with zero stepped jumps.',
    image: './images/edge-glide.png',
    alt: 'Macro studio close-up of brushed dark aluminum deck and frosted glass right edge volume rail',
    liveBadge: 'Volume · 74%',
    highlights: [
      'Full 0–100% range mapped smoothly across the trackpad height',
      'Automatically unmutes the moment you slide up from zero',
      'Zero cursor drift — your pointer stays locked in place',
    ],
  },
  {
    id: 'moment-mute',
    zoneKey: 'topRight',
    zoneLabel: 'Top-Right Corner',
    icon: SpeakerSlash,
    title: 'Silence the room in a single tap',
    shortLabel: 'Instant Mute',
    body: 'Someone walks in or a call starts. One quick touch on the top-right corner mutes audio immediately without moving your cursor.',
    image: './images/hero-trackpad.png',
    alt: 'Sleek anodized titanium laptop deck highlighting the top-right quick-mute corner zone',
    liveBadge: 'Audio · Muted',
    highlights: [
      'Triggers in under a millisecond with crisp on-screen feedback',
      'Swallows the tap so it never clicks whatever sits under your pointer',
      'Slide down from the same corner to transition straight into volume',
    ],
  },
  {
    id: 'moment-playpause',
    zoneKey: 'topLeft',
    zoneLabel: 'Top-Left Corner',
    icon: PlayPause,
    title: 'Keep your hands in flow',
    shortLabel: 'Play / Pause',
    body: 'Tap the top-left corner to pause or resume music and video. Every multi-finger swipe and click in the center stays untouched.',
    image: './images/corner-flow.png',
    alt: 'Elevated close-up of the matte dark glass trackpad showing the top-left play and pause zone',
    liveBadge: 'Media · Playing',
    highlights: [
      'Controls browsers, Spotify, and desktop media players seamlessly',
      'Center glass keeps 1–5 finger swipes, pinches, and clicks 100% native',
      'Turn any single corner or edge off live with zero restart',
    ],
  },
]

const SCRUB_STATEMENT =
  'Your trackpad already has more precision than any function key. Put volume, brightness, mute, and playback right beneath your fingertips.'

function MiniZoneDiagram({ active }: { active: MomentItem['zoneKey'] }) {
  return (
    <div
      className="relative w-24 h-16 rounded-lg border border-white/15 bg-[#0C0F14] shrink-0 overflow-hidden"
      aria-hidden="true"
    >
      {/* Left rail */}
      <div
        className={`absolute left-1.5 top-3.5 bottom-1.5 w-1.5 rounded-full transition-all duration-300 ${
          active === 'left'
            ? 'bg-[#38BDF8] shadow-[0_0_12px_rgba(56,189,248,0.85)]'
            : 'bg-white/10'
        }`}
      />
      {/* Right rail */}
      <div
        className={`absolute right-1.5 top-3.5 bottom-1.5 w-1.5 rounded-full transition-all duration-300 ${
          active === 'right'
            ? 'bg-[#38BDF8] shadow-[0_0_12px_rgba(56,189,248,0.85)]'
            : 'bg-white/10'
        }`}
      />
      {/* Top-Left corner */}
      <div
        className={`absolute left-1 top-1 w-4 h-3 rounded-[4px] transition-all duration-300 ${
          active === 'topLeft'
            ? 'bg-[#38BDF8] shadow-[0_0_12px_rgba(56,189,248,0.85)]'
            : 'bg-white/10'
        }`}
      />
      {/* Top-Right corner */}
      <div
        className={`absolute right-1 top-1 w-4 h-3 rounded-[4px] transition-all duration-300 ${
          active === 'topRight'
            ? 'bg-[#38BDF8] shadow-[0_0_12px_rgba(56,189,248,0.85)]'
            : 'bg-white/10'
        }`}
      />
      {/* Subtle center glass sheen */}
      <div className="absolute inset-x-5 inset-y-4 rounded border border-white/[0.06]" />
    </div>
  )
}

export function ScrollStorySection() {
  const sectionRef = useRef<HTMLElement>(null)
  const scrubRef = useRef<HTMLDivElement>(null)
  const [activeIdx, setActiveIdx] = useState(0)

  useEffect(() => {
    const prefersReduced = window.matchMedia('(prefers-reduced-motion: reduce)').matches

    const ctx = gsap.context(() => {
      // Track active card while scrolling (runs even with reduced motion so left panel stays in sync)
      const cards = gsap.utils.toArray<HTMLElement>('.story-card')
      cards.forEach((card, idx) => {
        ScrollTrigger.create({
          trigger: card,
          start: 'top 52%',
          end: 'bottom 45%',
          onEnter: () => setActiveIdx(idx),
          onEnterBack: () => setActiveIdx(idx),
        })

        if (!prefersReduced) {
          const media = card.querySelector('.story-media')
          if (media) {
            gsap.fromTo(
              media,
              { scale: 0.94, opacity: 0.78 },
              {
                scale: 1,
                opacity: 1,
                ease: 'none',
                scrollTrigger: {
                  trigger: card,
                  start: 'top 88%',
                  end: 'center center',
                  scrub: 0.6,
                },
              }
            )
          }
        }
      })

      if (!prefersReduced && scrubRef.current) {
        const words = scrubRef.current.querySelectorAll('.scrub-word')
        gsap.fromTo(
          words,
          { opacity: 0.16 },
          {
            opacity: 1,
            stagger: 0.08,
            ease: 'none',
            scrollTrigger: {
              trigger: scrubRef.current,
              start: 'top 80%',
              end: 'bottom 45%',
              scrub: 0.8,
            },
          }
        )
      }
    }, sectionRef)

    return () => ctx.revert()
  }, [])

  const current = MOMENTS[activeIdx]
  const CurrentIcon = current.icon

  const scrollToCard = (id: string, idx: number) => {
    setActiveIdx(idx)
    const el = document.getElementById(id)
    if (el) el.scrollIntoView({ behavior: 'smooth', block: 'center' })
  }

  return (
    <section ref={sectionRef} id="moments" className="py-28 md:py-40 border-t border-white/[0.06]">
      <div className="container-main">
        {/* Scrubbed Editorial Statement */}
        <div ref={scrubRef} className="max-w-4xl mb-20 md:mb-28">
          <p className="text-section-h2 font-medium text-white leading-[1.15]">
            {SCRUB_STATEMENT.split(' ').map((word, idx) => (
              <span key={idx} className="scrub-word inline-block mr-[0.28em]">
                {word}
              </span>
            ))}
          </p>
        </div>

        {/* Sticky Split Story: Rich Scroll-Synchronized Feature Explorer (left) + Visual Cards (right) */}
        <div className="grid grid-cols-1 lg:grid-cols-12 gap-10 lg:gap-12 items-start">
          <div className="lg:col-span-5 lg:sticky lg:top-24 space-y-6">
            <div className="space-y-3.5">
              <h2 className="text-section-h2 font-semibold text-white">
                Built for how you actually use a laptop.
              </h2>
              <p className="text-fluid-body text-[#9298A4] max-w-[44ch]">
                No awkward key combinations or hunting for top-bar sliders. Just natural muscle memory along the glass edges you already rest on.
              </p>
            </div>

            {/* Interactive 4-Part Scroll Navigation Strip */}
            <div className="grid grid-cols-2 gap-2">
              {MOMENTS.map((m, idx) => {
                const Icon = m.icon
                const isActive = idx === activeIdx
                return (
                  <button
                    key={m.id}
                    type="button"
                    onClick={() => scrollToCard(m.id, idx)}
                    className={`btn-tactile flex items-center gap-2.5 rounded-xl border px-3.5 py-2.5 text-left text-sm cursor-pointer ${
                      isActive
                        ? 'border-[#38BDF8]/45 bg-[#38BDF8]/10 text-white'
                        : 'border-white/[0.07] bg-white/[0.02] text-[#9298A4] hover:text-white hover:bg-white/[0.05]'
                    }`}
                  >
                    <Icon
                      size={17}
                      className={isActive ? 'text-[#38BDF8] shrink-0' : 'text-[#6B7280] shrink-0'}
                    />
                    <span className="font-medium truncate">{m.shortLabel}</span>
                  </button>
                )
              })}
            </div>

            {/* Live Active-Part Breakdown Panel (updates smoothly as you scroll) */}
            <div className="glass-panel rounded-2xl p-6 space-y-5 transition-all duration-300">
              <div className="flex items-center justify-between gap-4">
                <div className="space-y-1 min-w-0">
                  <div className="inline-flex items-center gap-2 text-xs font-mono text-[#38BDF8]">
                    <CurrentIcon size={15} />
                    <span>{current.zoneLabel}</span>
                  </div>
                  <h3 className="text-lg font-semibold text-white leading-snug">
                    {current.title}
                  </h3>
                </div>
                <MiniZoneDiagram active={current.zoneKey} />
              </div>

              <ul className="space-y-2.5 pt-1 border-t border-white/[0.07]">
                {current.highlights.map((line) => (
                  <li key={line} className="flex items-start gap-2.5 text-sm text-[#C4CAD6]">
                    <CheckCircle
                      size={17}
                      weight="fill"
                      className="text-[#38BDF8]/90 shrink-0 mt-0.5"
                    />
                    <span>{line}</span>
                  </li>
                ))}
              </ul>
            </div>
          </div>

          {/* Right Scrolling Visual Story Cards */}
          <div className="lg:col-span-7 flex flex-col gap-10">
            {MOMENTS.map((item, idx) => {
              const Icon = item.icon
              const isActive = idx === activeIdx
              return (
                <article
                  id={item.id}
                  key={item.id}
                  className={`story-card group rounded-2xl border overflow-hidden transition-colors duration-300 ${
                    isActive
                      ? 'border-[#38BDF8]/35 bg-[#0F131B]'
                      : 'border-white/[0.08] bg-[#0C0E14]'
                  }`}
                >
                  <div className="relative overflow-hidden aspect-[16/9] bg-[#0A0C10]">
                    <img
                      src={item.image}
                      alt={item.alt}
                      className="story-media w-full h-full object-cover transition-transform duration-700 ease-out group-hover:scale-105"
                    />
                    {/* Soft vignette + crisp floating live-state indicator pill */}
                    <div
                      className="pointer-events-none absolute inset-0"
                      style={{
                        background:
                          'linear-gradient(180deg, rgba(8,10,14,0.08) 0%, rgba(8,10,14,0.55) 100%)',
                      }}
                    />
                    <div className="absolute bottom-4 left-4 glass-panel rounded-full px-3.5 py-1.5 inline-flex items-center gap-2 text-xs font-medium text-white">
                      <Icon size={15} className="text-[#38BDF8]" />
                      <span>{item.liveBadge}</span>
                    </div>
                  </div>
                  <div className="p-6 md:p-8 flex items-start gap-4">
                    <div className="w-10 h-10 rounded-xl bg-[#38BDF8]/12 border border-[#38BDF8]/25 flex items-center justify-center shrink-0 mt-0.5">
                      <Icon size={20} className="text-[#38BDF8]" />
                    </div>
                    <div className="space-y-2">
                      <h3 className="text-card-h3 font-semibold text-white">{item.title}</h3>
                      <p className="text-fluid-body text-[#9298A4] max-w-[54ch]">{item.body}</p>
                    </div>
                  </div>
                </article>
              )
            })}
          </div>
        </div>
      </div>
    </section>
  )
}
