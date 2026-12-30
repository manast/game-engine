import { defineConfig } from 'vitepress'

const repositoryName = process.env.GITHUB_REPOSITORY?.split('/')[1]
const base = repositoryName && !repositoryName.endsWith('.github.io')
  ? `/${repositoryName}/`
  : '/'
const repository = process.env.GITHUB_REPOSITORY
const repositoryBranch = process.env.DOCS_BRANCH ?? 'main'

export default defineConfig({
  title: 'Retro Game Engine',
  description: 'A 16-bit DOS game engine for Mode X games in C',
  base,
  cleanUrls: true,
  lastUpdated: true,
  srcExclude: ['node_modules/**'],
  rewrites: {
    'README.md': 'index.md'
  },
  ignoreDeadLinks: [/(?:^|\/)\.\.\//],
  markdown: {
    languageAlias: {
      dos: 'batch',
      nasm: 'asm'
    },
    config(md) {
      if (!repository) return

      md.core.ruler.after('inline', 'repository-source-links', (state) => {
        for (const token of state.tokens) {
          if (token.type !== 'inline' || !token.children) continue

          for (const child of token.children) {
            if (child.type !== 'link_open') continue

            const hrefIndex = child.attrIndex('href')
            if (hrefIndex < 0) continue

            const href = child.attrs![hrefIndex][1]
            if (!href.startsWith('../')) continue

            const sourcePath = href.replace(/^(?:\.\.\/)+/, '')
            child.attrs![hrefIndex][1] =
              `https://github.com/${repository}/blob/${repositoryBranch}/${sourcePath}`
          }
        }
      })
    }
  },
  head: [
    ['meta', { name: 'theme-color', content: '#11100d' }]
  ],
  themeConfig: {
    logo: '/logo.svg',
    siteTitle: 'Retro Game Engine',
    nav: [
      { text: 'Guide', link: '/QUICK_START' },
      { text: 'Architecture', link: '/ARCHITECTURE' },
      { text: 'Systems', link: '/#build-a-game-by-system' },
      { text: 'Demos', link: '/DEMO_GUIDE' }
    ],
    sidebar: [
      {
        text: 'Start Here',
        items: [
          { text: 'Documentation Index', link: '/' },
          { text: 'Quick Start', link: '/QUICK_START' },
          { text: 'Game Authoring Guide', link: '/GAME_AUTHORING_GUIDE' },
          { text: 'Demo Guide', link: '/DEMO_GUIDE' },
          { text: 'Engine Architecture', link: '/ARCHITECTURE' }
        ]
      },
      {
        text: 'Rendering',
        collapsed: false,
        items: [
          { text: 'Mode X Architecture', link: '/MODEX_ARCHITECTURE' },
          { text: 'Mode X Scrolling', link: '/MODE_X_SCROLLING' },
          { text: 'Mode X Game Loop', link: '/MODEX_GAME_LOOP' },
          { text: 'Render Pipeline', link: '/RENDER_PIPELINE' },
          { text: 'Scanline Pipeline', link: '/SCANLINE_PIPELINE' },
          { text: 'Sprite Blitting', link: '/MODEX_SPRITE_BLITTING' },
          { text: 'Sprite Cache', link: '/SPRITE_CACHE_ARCHITECTURE' },
          { text: 'Sprite Batch', link: '/SPRITE_BATCH' },
          { text: 'Top-Down 2.5D Depth', link: '/DEPTH_SCENE' },
          { text: 'Composite Actors', link: '/COMPOSITE_ACTOR_SYSTEM' },
          { text: 'Band Scroller', link: '/MODEX_BAND_SCROLLER' },
          { text: 'Parallax Demo', link: '/PARALLAX_DEMO' },
          { text: 'Dual Scrolling', link: '/DUAL_SCROLLING_SUMMARY' },
          { text: 'Mode X Design', link: '/MODE-X-DESIGN' }
        ]
      },
      {
        text: 'Assets and Color',
        collapsed: true,
        items: [
          { text: 'VRAM Assets', link: '/VRAM_ASSETS' },
          { text: 'VRAM Cache', link: '/VRAM_CACHE' },
          { text: 'Mode X Cache Manager', link: '/MODEX_CACHE_SYSTEM' },
          { text: 'Palette System', link: '/PALETTE_SYSTEM' },
          { text: 'Test Assets', link: '/TEST_ASSETS' }
        ]
      },
      {
        text: 'Gameplay Systems',
        collapsed: true,
        items: [
          { text: 'Camera', link: '/CAMERA_SYSTEM' },
          { text: 'Collision', link: '/COLLISION_SYSTEM' },
          { text: 'Entities', link: '/ENTITY_SYSTEM' },
          { text: 'NPCs', link: '/NPC_SYSTEM' },
          { text: 'Levels', link: '/LEVEL_SYSTEM' },
          { text: 'Paths', link: '/PATH_SYSTEM' },
          { text: 'Spawning', link: '/SPAWN_SYSTEM' },
          { text: 'Power-Ups', link: '/POWERUP_SYSTEM' }
        ]
      },
      {
        text: 'Audio',
        collapsed: true,
        items: [
          { text: 'Audio Architecture', link: '/AUDIO_SYSTEM' },
          { text: 'MOD Player', link: '/MOD_PLAYER' },
          { text: 'RAD Player', link: '/RAD_PLAYER' },
          { text: 'A2M Player', link: '/A2M_PLAYER' }
        ]
      },
      {
        text: 'Legacy Mode 0Dh',
        collapsed: true,
        items: [
          { text: 'Tilemap Quick Reference', link: '/TILEMAP_QUICK_REFERENCE' },
          { text: 'Tilemap Implementation', link: '/TILEMAP_IMPLEMENTATION_GUIDE' },
          { text: 'Legacy Scrolling Filename', link: '/MODE-X-SCROLLING' }
        ]
      }
    ],
    outline: {
      level: [2, 3],
      label: 'On this page'
    },
    search: {
      provider: 'local'
    },
    editLink: repository ? {
      pattern: `https://github.com/${repository}/edit/${repositoryBranch}/docs/:path`,
      text: 'Edit this page on GitHub'
    } : undefined,
    footer: {
      message: 'Built for DOS, documented for the web.'
    },
    docFooter: {
      prev: 'Previous',
      next: 'Next'
    }
  }
})