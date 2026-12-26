import { useEffect, useRef } from 'react'
import { gsap } from 'gsap'
import { ScrollTrigger } from 'gsap/ScrollTrigger'
import { Sun, SpeakerHigh, SpeakerSlash, PlayPause } from '@phosphor-icons/react'

gsap.registerPlugin(ScrollTrigger)

const MOMENTS = [
  {
    icon: Sun,
    title: 'Dim the room at midnight',
    body: 'Glide down the left edge to drop screen glare smoothly to 1%. Never hunt for dark function keys again.',
    image: './images/desk-atmosphere.png',
    alt: 'Dark minimalist laptop workstation with calm night illumination',
  },
  {
    icon: SpeakerHigh,
    title: 'Precision volume in one motion',
    body: 'The entire right edge maps 0 to 100%. Slide up for clarity or down for background focus with zero stepped jumps.',
    image: './images/edge-glide.png',
    alt: 'Macro view of glowing right edge slider on frosted dark glass trackpad',
  },
  {
    icon: SpeakerSlash,
    title: 'Silence the room in a single tap',
    body: 'Someone walks in or a call starts. One quick touch on the top-right corner mutes audio immediately without moving your cursor.',
    image: './images/hero-trackpad.png',
    alt: 'Anodized dark laptop trackpad showing subtle corner highlight zones',
  },
  {
    icon: PlayPause,
    title: 'Keep your hands in flow',
    body: 'Tap the top-left corner to pause or resume music and video. Every multi-finger swipe and click in the center stays untouched.',
    image: './images/desk-atmosphere.png',
    alt: 'Clean laptop desk setup built for uninterrupted flow',
  },
]

const SCRUB_STATEMENT =
  'Your trackpad already has more precision than any function key. Put volume, brightness, mute, and playback right beneath your fingertips.'

export function ScrollStorySection() {
  const sectionRef = useRef<HTMLElement>(null)
  const scrubRef = useRef<HTMLDivElement>(null)

  useEffect(() => {
    const prefersReduced = window.matchMedia('(prefers-reduced-motion: reduce)').matches
    if (prefersReduced) return

    const ctx = gsap.context(() => {
      // Scrubbed editorial word-by-word reveal
      if (scrubRef.current) {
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

      // Scale & reveal each story card visual as it enters view
      const cards = gsap.utils.toArray<HTMLElement>('.story-card')
      cards.forEach((card) => {
        const media = card.querySelector('.story-media')
        if (!media) return
        gsap.fromTo(
          media,
          { scale: 0.9, opacity: 0.55 },
          {
            scale: 1,
            opacity: 1,
            ease: 'none',
            scrollTrigger: {
              trigger: card,
              start: 'top 85%',
              end: 'center center',
              scrub: 0.6,
            },
          }
        )
      })
    }, sectionRef)

    return () => ctx.revert()
  }, [])

  return (
    <section ref={sectionRef} id="moments" className="py-28 md:py-40 border-t border-white/[0.06]">
      <div className="container-main">
        {/* Scrubbed Editorial Statement */}
        <div ref={scrubRef} className="max-w-4xl mb-24 md:mb-32">
          <p className="text-section-h2 font-medium text-white leading-[1.15]">
            {SCRUB_STATEMENT.split(' ').map((word, idx) => (
              <span key={idx} className="scrub-word inline-block mr-[0.28em]">
                {word}
              </span>
            ))}
          </p>
        </div>

        {/* Sticky Split Story (sticky left column on desktop, clean stack on mobile) */}
        <div className="grid grid-cols-1 lg:grid-cols-12 gap-10 lg:gap-14 items-start">
          <div className="lg:col-span-5 lg:sticky lg:top-28 space-y-5">
            <h2 className="text-section-h2 font-semibold text-white">
              Built for how you actually use a laptop.
            </h2>
            <p className="text-fluid-body text-[#9298A4] max-w-[44ch]">
              No awkward key combinations. No hunting for tiny icons in the top bar. Just natural muscle memory along the glass edges you already rest on.
            </p>
          </div>

          <div className="lg:col-span-7 flex flex-col gap-10">
            {MOMENTS.map((item) => {
              const Icon = item.icon
              return (
                <article
                  key={item.title}
                  className="story-card group rounded-2xl border border-white/[0.08] bg-[#0D1016] overflow-hidden"
                >
                  <div className="overflow-hidden aspect-[16/9] bg-[#07080A]">
                    <img
                      src={item.image}
                      alt={item.alt}
                      className="story-media w-full h-full object-cover transition-transform duration-700 ease-out group-hover:scale-105"
                    />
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
