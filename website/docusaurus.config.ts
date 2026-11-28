// SPDX-License-Identifier: MIT
import { themes as prismThemes } from 'prism-react-renderer';
import type { Config } from '@docusaurus/types';
import type * as Preset from '@docusaurus/preset-classic';

const config: Config = {
  title: 'Shuttle',
  tagline: 'A five-track instrument for the Sonicware ELZ_1, on Hako',
  favicon: 'img/favicon.png',

  future: {
    v4: true,
  },

  url: 'https://shuttle.chalkwalkmusic.com',
  baseUrl: '/',

  organizationName: 'chalkwalk',
  projectName: 'shuttle',

  onBrokenLinks: 'throw',

  i18n: {
    defaultLocale: 'en',
    locales: ['en'],
  },

  presets: [
    [
      'classic',
      {
        docs: {
          sidebarPath: './sidebars.ts',
          routeBasePath: 'docs',
          editUrl: 'https://github.com/chalkwalk/shuttle/tree/main/website/',
        },
        blog: false,
        theme: {
          customCss: './src/css/custom.css',
        },
      } satisfies Preset.Options,
    ],
  ],

  themeConfig: {
    image: 'img/social-card.png',
    colorMode: {
      defaultMode: 'dark',
      respectPrefersColorScheme: true,
    },
    navbar: {
      title: 'Shuttle',
      // Decorative: the title beside it carries the name.
      logo: { alt: '', src: 'img/logo.png' },
      items: [
        { type: 'docSidebar', sidebarId: 'docsSidebar', position: 'left', label: 'Manual' },
        { href: 'pathname:///try/', label: 'Try it', position: 'left' },
        { to: '/docs/install', label: 'Install', position: 'left' },
        { href: 'https://github.com/chalkwalk/shuttle', label: 'GitHub', position: 'right' },
      ],
    },
    footer: {
      style: 'dark',
      links: [
        {
          title: 'Play',
          items: [
            { label: 'Try it in a browser', href: 'pathname:///try/' },
            { label: 'Install', to: '/docs/install' },
            { label: 'The manual', to: '/docs/manual' },
            { label: 'A better GM font', to: '/docs/gm-font' },
          ],
        },
        {
          title: 'Make',
          items: [
            { label: 'Songs', to: '/docs/songs' },
            { label: 'Writing a module', to: '/docs/modules' },
            { label: 'Hako', href: 'https://hako.chalkwalkmusic.com' },
          ],
        },
        {
          title: 'Project',
          items: [
            { label: 'GitHub', href: 'https://github.com/chalkwalk/shuttle' },
            { label: 'Contributing', href: 'https://github.com/chalkwalk/shuttle/blob/main/CONTRIBUTING.md' },
          ],
        },
      ],
      copyright: `Shuttle is free software under the MIT licence. Copyright &copy; ${new Date().getFullYear()} ChalkWalk. Not by, affiliated with or supported by Sonicware; ELZ_1 is Sonicware's trademark.`,
    },
    prism: {
      theme: prismThemes.github,
      darkTheme: prismThemes.dracula,
      additionalLanguages: ['bash', 'c', 'python'],
    },
  } satisfies Preset.ThemeConfig,
};

export default config;
