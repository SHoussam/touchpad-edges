import { useEffect, useRef, useState } from 'react'
import { gsap } from 'gsap'
import { ScrollTrigger } from 'gsap/ScrollTrigger'
import {
  ArrowRight,
  Check,
  Copy,
  GithubLogo,
  Lightning,
  HandSwipeRight,
  Sliders,
  CornersOut,
} from '@phosphor-icons/react'
import { HeroScene3D } from './components/HeroScene3D'
import { InteractiveTrackpad3D } from './components/InteractiveTrackpad3D'
import { ScrollStorySection } from './components/ScrollStorySection'

gsap.registerPlugin(ScrollTrigger)

const INSTALL_CMD = `git clone https://github.com/SHoussam/touchpad-edges.git && cd touchpad-edges && make install`

export default function App() {
  const pageRef = useRef<HTMLDivElement>(null)
  const [copied, setCopied] = useState(false)

  useEffect(() => {
    const prefersReduced = window.matchMedia('(prefers-reduced-motion: reduce)').matches
    if (prefersReduced) return

    const ctx = gsap.context(() => {
      gsap.from('.hero-reveal', {
        y: 26,
        opacity: 0,
        duration: 0.85,
        stagger: 0.1,
        ease: 'power3.out',
        clearProps: 'transform,opacity',
      })

      gsap.utils.toArray<HTMLElement>('.bento-tile').forEach((tile, idx) => {
        gsap.from(tile, {
          y: 28,
          opacity: 0,
          duration: 0.7,
          delay: (idx % 2) * 0.08,
          ease: 'power2.out',
          clearProps: 'transform,opacity',
          scrollTrigger: {
            trigger: tile,
            start: 'top 86%',
            once: true,
          },
        })
      })
    }, pageRef)

    return () => ctx.revert()
  }, [])

  const handleCopy = async () => {
    try {
      await navigator.clipboard.writeText(INSTALL_CMD)
      setCopied(true)
      window.setTimeout(() => setCopied(false), 2000)
    } catch {
      setCopied(false)
    }
  }

  return (
    <div ref={pageRef} className="min-h-screen bg-[#07080A] text-[#F4F5F7]">
      {/* Floating Single-Line Navigation */}
      <header className="fixed top-4 inset-x-0 z-50 px-4">
        <nav
          aria-label="Primary navigation"
          className="container-main max-w-5xl h-16 rounded-full glass-panel px-5 sm:px-6 flex items-center justify-between gap-4"
        >
          <a href="#" className="inline-flex items-center gap-2.5 text-white font-semibold tracking-tight whitespace-nowrap">
            <span className="w-7 h-7 rounded-lg bg-[#38BDF8]/15 border border-[#38BDF8]/40 flex items-center justify-center">
              <CornersOut size={16} className="text-[#38BDF8]" />
            </span>
            <span>Touchpad Edges</span>
          </a>

          <div className="hidden md:flex items-center gap-7 text-sm text-[#A1A8B5]">
            <a href="#playground" className="hover:text-white transition-colors whitespace-nowrap">
              3D Playground
            </a>
            <a href="#features" className="hover:text-white transition-colors whitespace-nowrap">
              Design
            </a>
            <a href="#moments" className="hover:text-white transition-colors whitespace-nowrap">
              In Practice
            </a>
          </div>

          <a
            href="#setup"
            className="btn-tactile shrink-0 inline-flex items-center gap-1.5 rounded-full bg-[#F4F5F7] text-[#07080A] px-4 py-2 text-sm font-semibold hover:bg-white whitespace-nowrap"
          >
            Get It Free
          </a>
        </nav>
      </header>

      <main className="overflow-x-clip w-full max-w-full">
        {/* 1. ATTENTION — Split Cinematic Hero (fits cleanly in 100dvh, max pt-24) */}
        <section className="relative min-h-[100dvh] flex items-center pt-24 pb-16 studio-grain">
          <div
            className="pointer-events-none absolute inset-0"
            style={{
              background:
                'radial-gradient(50% 45% at 72% 45%, rgba(56,189,248,0.12) 0%, rgba(7,8,10,0) 70%)',
            }}
          />

          <div className="container-main relative z-10 grid grid-cols-1 lg:grid-cols-12 gap-10 lg:gap-12 items-center">
            <div className="lg:col-span-6 space-y-6">
              <h1 className="hero-reveal text-hero font-semibold text-white max-w-2xl">
                Slide your trackpad edges.
                <br />
                Control everything.
              </h1>

              <p className="hero-reveal text-fluid-body text-[#9298A4] max-w-[46ch]">
                Turn the left and right edges of your laptop trackpad into smooth brightness and volume sliders, with instant corner taps for play and mute.
              </p>

              <div className="hero-reveal flex flex-wrap items-center gap-3.5 pt-2">
                <a
                  href="#playground"
                  className="btn-tactile inline-flex items-center gap-2 rounded-full bg-[#38BDF8] text-[#05080D] px-6 py-3.5 text-sm sm:text-base font-semibold hover:bg-[#7DD3FC] whitespace-nowrap"
                >
                  Try the 3D Pad
                  <ArrowRight size={18} weight="bold" />
                </a>
                <a
                  href="#setup"
                  className="btn-tactile inline-flex items-center gap-2 rounded-full border border-white/15 bg-white/[0.04] text-white px-6 py-3.5 text-sm sm:text-base font-medium hover:bg-white/[0.09] whitespace-nowrap"
                >
                  Quick Setup
                </a>
              </div>
            </div>

            <div className="lg:col-span-6 hero-reveal">
              <HeroScene3D />
            </div>
          </div>
        </section>

        {/* 2. INTEREST — Live Interactive 3D Trackpad Playground */}
        <section id="playground" className="py-24 md:py-36 border-t border-white/[0.06]">
          <div className="container-wide">
            <div className="max-w-3xl mb-12 space-y-4">
              <p className="text-xs font-mono uppercase tracking-[0.2em] text-[#38BDF8]">
                Interactive Demo
              </p>
              <h2 className="text-section-h2 font-semibold text-white">
                Feel it before you install it.
              </h2>
              <p className="text-fluid-body text-[#9298A4] max-w-[58ch]">
                Drag along the glowing edges on the 3D trackpad below to adjust volume and studio brightness in real time, or tap either top corner.
              </p>
            </div>

            <InteractiveTrackpad3D />
          </div>
        </section>

        {/* 3. INTEREST — Gapless 4-Cell Bento Grid (3-col x 2-row: 2+1 / 1+2 = 0 voids) */}
        <section id="features" className="py-24 md:py-36 border-t border-white/[0.06]">
          <div className="container-main">
            <div className="max-w-3xl mb-14 space-y-4">
              <h2 className="text-section-h2 font-semibold text-white">
                Invisible until the moment you need it.
              </h2>
              <p className="text-fluid-body text-[#9298A4] max-w-[56ch]">
                Every edge interaction is tuned to feel native to your laptop glass — never fighting your cursor or multi-finger gestures.
              </p>
            </div>

            <div className="grid grid-cols-1 md:grid-cols-3 grid-flow-dense gap-5">
              {/* Cell 1: Wide 2-col visual tile */}
              <div className="bento-tile md:col-span-2 group relative rounded-2xl overflow-hidden border border-white/[0.08] bg-[#0D1016] min-h-[340px] flex flex-col justify-end p-7 md:p-9">
                <img
                  src="./images/edge-glide.png"
                  alt="Right edge volume slider glowing along dark glass trackpad"
                  className="absolute inset-0 w-full h-full object-cover opacity-55 transition-transform duration-700 ease-out group-hover:scale-105"
                />
                <div
                  className="absolute inset-0"
                  style={{
                    background:
                      'linear-gradient(180deg, rgba(7,8,10,0.15) 0%, rgba(7,8,10,0.88) 78%, rgba(7,8,10,0.96) 100%)',
                  }}
                />
                <div className="relative z-10 max-w-lg space-y-2.5">
                  <h3 className="text-card-h3 font-semibold text-white">
                    Continuous 0–100% edge rails
                  </h3>
                  <p className="text-fluid-body text-[#B4BAC6]">
                    Slide from bottom to top for the full range in one smooth gesture — no clunky stepped clicks, no cursor drift, and zero accidental clicks when tapping corners.
                  </p>
                </div>
              </div>

              {/* Cell 2: 1-col tactile card */}
              <div className="bento-tile md:col-span-1 rounded-2xl border border-white/[0.08] bg-gradient-to-b from-[#121620] to-[#0B0D12] p-7 md:p-8 flex flex-col justify-between min-h-[340px]">
                <div className="w-11 h-11 rounded-xl bg-[#38BDF8]/12 border border-[#38BDF8]/25 flex items-center justify-center">
                  <HandSwipeRight size={22} className="text-[#38BDF8]" />
                </div>
                <div className="space-y-3">
                  <h3 className="text-card-h3 font-semibold text-white">
                    Smart inward escape
                  </h3>
                  <p className="text-fluid-body text-[#9298A4]">
                    Land near an edge by accident? Swipe inward, drop a second finger, or press click and your cursor takes over without missing a beat.
                  </p>
                </div>
              </div>

              {/* Cell 3: 1-col calm efficiency card */}
              <div className="bento-tile md:col-span-1 rounded-2xl border border-white/[0.08] bg-[#0D1016] p-7 md:p-8 flex flex-col justify-between min-h-[340px]">
                <div className="w-11 h-11 rounded-xl bg-[#38BDF8]/12 border border-[#38BDF8]/25 flex items-center justify-center">
                  <Lightning size={22} className="text-[#38BDF8]" />
                </div>
                <div className="space-y-3">
                  <div className="text-4xl font-semibold tracking-tight text-white">
                    0% <span className="text-base font-normal text-[#88909E]">idle CPU</span>
                  </div>
                  <h3 className="text-card-h3 font-semibold text-white">
                    Zero lag. Zero battery drain.
                  </h3>
                  <p className="text-fluid-body text-[#9298A4]">
                    Sleeps completely until you touch the glass, stays under 1 MB of memory, and responds in under a millisecond.
                  </p>
                </div>
              </div>

              {/* Cell 4: Wide 2-col customization visual tile */}
              <div className="bento-tile md:col-span-2 group relative rounded-2xl overflow-hidden border border-white/[0.08] bg-[#0D1016] min-h-[340px] flex flex-col justify-end p-7 md:p-9">
                <img
                  src="./images/desk-atmosphere.png"
                  alt="Minimalist dark laptop workstation with edge glow"
                  className="absolute inset-0 w-full h-full object-cover opacity-50 transition-transform duration-700 ease-out group-hover:scale-105"
                />
                <div
                  className="absolute inset-0"
                  style={{
                    background:
                      'linear-gradient(180deg, rgba(7,8,10,0.12) 0%, rgba(7,8,10,0.88) 76%, rgba(7,8,10,0.96) 100%)',
                  }}
                />
                <div className="relative z-10 max-w-xl space-y-2.5">
                  <div className="inline-flex items-center gap-2 text-xs font-medium text-[#7DD3FC]">
                    <Sliders size={15} />
                    <span>Live-reload preferences</span>
                  </div>
                  <h3 className="text-card-h3 font-semibold text-white">
                    Keep only the edges you love
                  </h3>
                  <p className="text-fluid-body text-[#B4BAC6]">
                    Want just volume and mute? Disable the left edge or top-left corner in one line, swap actions, or adjust strip width and apply changes instantly with no restart.
                  </p>
                </div>
              </div>
            </div>
          </div>
        </section>

        {/* 4. DESIRE — GSAP Scrubbed Statement + Sticky Story Chapters */}
        <ScrollStorySection />

        {/* 5. ACTION — Clean 30-Second Setup & Footer */}
        <section id="setup" className="py-28 md:py-40 border-t border-white/[0.06] studio-grain">
          <div className="container-main">
            <div className="glass-panel rounded-3xl p-8 sm:p-12 md:p-16 relative overflow-hidden">
              <div
                className="pointer-events-none absolute -top-24 right-0 w-96 h-96 rounded-full opacity-25 blur-3xl"
                style={{ background: 'radial-gradient(circle, #38BDF8 0%, transparent 70%)' }}
              />

              <div className="relative z-10 max-w-4xl space-y-6">
                <p className="text-xs font-mono uppercase tracking-[0.2em] text-[#38BDF8]">
                  Ready in 30 Seconds
                </p>
                <h2 className="text-section-h2 font-semibold text-white">
                  Give your trackpad edges a job.
                </h2>
                <p className="text-fluid-body text-[#9298A4] max-w-[54ch]">
                  Open-source, free, and built for Linux Wayland laptops with PipeWire and Hyprland. Install once and forget it is running.
                </p>

                {/* Single clean copyable install bar */}
                <div className="flex flex-col sm:flex-row items-stretch sm:items-center gap-3 pt-2">
                  <div className="cmd-scroll flex-1 rounded-xl border border-white/10 bg-[#07080A]/90 px-4 py-3.5 font-mono text-xs sm:text-[13px] text-[#D1D6E0] overflow-x-auto whitespace-nowrap">
                    {INSTALL_CMD}
                  </div>
                  <button
                    type="button"
                    onClick={handleCopy}
                    className="btn-tactile shrink-0 inline-flex items-center justify-center gap-2 rounded-xl bg-[#38BDF8] text-[#05080D] px-5 py-3.5 text-sm font-semibold hover:bg-[#7DD3FC] cursor-pointer whitespace-nowrap"
                  >
                    {copied ? <Check size={17} weight="bold" /> : <Copy size={17} />}
                    {copied ? 'Copied' : 'Copy Command'}
                  </button>
                </div>

                <div className="flex flex-wrap items-center gap-4 pt-3 text-sm text-[#9298A4]">
                  <a
                    href="https://github.com/SHoussam/touchpad-edges"
                    target="_blank"
                    rel="noreferrer"
                    className="inline-flex items-center gap-2 text-white hover:text-[#38BDF8] transition-colors font-medium"
                  >
                    <GithubLogo size={19} />
                    View on GitHub
                  </a>
                  <span className="text-white/20">/</span>
                  <span>Works with PipeWire, systemd-logind &amp; Omarchy OSD</span>
                </div>
              </div>
            </div>
          </div>
        </section>
      </main>

      <footer className="border-t border-white/[0.06] py-10">
        <div className="container-main flex flex-col sm:flex-row items-center justify-between gap-4 text-sm text-[#78808F]">
          <div className="inline-flex items-center gap-2 text-[#C7CDD8] font-medium">
            <CornersOut size={16} className="text-[#38BDF8]" />
            <span>Touchpad Edges</span>
          </div>
          <div className="flex items-center gap-6">
            <a href="#playground" className="hover:text-white transition-colors">
              3D Playground
            </a>
            <a href="#features" className="hover:text-white transition-colors">
              Design
            </a>
            <a
              href="https://github.com/SHoussam/touchpad-edges"
              target="_blank"
              rel="noreferrer"
              className="hover:text-white transition-colors"
            >
              GitHub
            </a>
          </div>
        </div>
      </footer>
    </div>
  )
}
