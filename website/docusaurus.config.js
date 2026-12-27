// @ts-check
// `@type` JSDoc annotations allow editor autocompletion and type checking
// (when paired with `@ts-check`).
// There are various equivalent ways to declare your Docusaurus config.
// See: https://docusaurus.io/docs/api/docusaurus-config

import {themes as prismThemes} from 'prism-react-renderer';

// This runs in Node.js - Don't use client-side code here (browser APIs, JSX...)

/** @type {import('@docusaurus/types').Config} */
const config = {
  title: 'ICEngine Docs',
  tagline: 'A C++23 game engine exploring real-time rendering, terrain, and simulation.',
  favicon: 'img/favicon.ico',

  // Future flags, see https://docusaurus.io/docs/api/docusaurus-config#future
  future: {
    v4: true, // Improve compatibility with the upcoming Docusaurus v4
  },

  // Set the production url of your site here
  url: 'https://JonKirkpatrick.github.io',
  // Set the /<baseUrl>/ pathname under which your site is served
  // For GitHub pages deployment, it is often '/<projectName>/'
  baseUrl: '/initial-conditions/',

  // GitHub pages deployment config.
  // If you aren't using GitHub pages, you don't need these.
  organizationName: 'JonKirkpatrick', // Usually your GitHub org/user name.
  projectName: 'initial-conditions', // Usually your repo name.

  onBrokenLinks: 'throw',

  // Even if you don't use internationalization, you can use this field to set
  // useful metadata like html lang. For example, if your site is Chinese, you
  // may want to replace "en" with "zh-Hans".
  i18n: {
    defaultLocale: 'en',
    locales: ['en'],
  },

  markdown: {
    format: 'detect',

    // Doxybook2 copies code comments into the front matter of the API pages unquoted, where a colon
    // or quote mark can break the build. Quote them before they are read.
    parseFrontMatter: async (params) => {
      if (!/[\\/]docs[\\/]api[\\/]/.test(params.filePath)) {
        return params.defaultParseFrontMatter(params);
      }
      const fileContent = params.fileContent.replace(/^---\r?\n[\s\S]*?\n---/, (header) =>
        header.replace(/^(title|summary): *(.*)$/gm, (_, key, text) => `${key}: ${JSON.stringify(text.trim())}`),
      );
      return params.defaultParseFrontMatter({...params, fileContent});
    },
  },

  presets: [
    [
      'classic',
      /** @type {import('@docusaurus/preset-classic').Options} */
      ({
        docs: {
          sidebarPath: './sidebars.js',
          editUrl:
            'https://github.com/JonKirkpatrick/initial-conditions/tree/main/website/docs/',
        },
        blog: {
          showReadingTime: true,
          feedOptions: {
            type: ['rss', 'atom'],
            xslt: true,
          },
          editUrl:
            'https://github.com/JonKirkpatrick/initial-conditions/tree/main/website/blog/',
          onInlineTags: 'warn',
          onInlineAuthors: 'warn',
          onUntruncatedBlogPosts: 'warn',
        },
        theme: {
          customCss: './src/css/custom.css',
        },
      }),
    ],
  ],

  themeConfig:
    /** @type {import('@docusaurus/preset-classic').ThemeConfig} */
    ({
      image: 'img/docusaurus-social-card.jpg',
      colorMode: {
        respectPrefersColorScheme: true,
      },
      navbar: {
        title: 'ICEngine Docs',
        logo: {
          alt: 'Initial Conditions Engine',
          src: 'img/Mohawk_Character.png',
        },
        items: [
          {
            type: 'docSidebar',
            sidebarId: 'apiSidebar',
            position: 'left',
            label: 'API Reference',
          },
          {
            type: 'docSidebar',
            sidebarId: 'tutorialSidebar',
            position: 'left',
            label: 'Docs',
          },
          {
            href: 'https://github.com/JonKirkpatrick/initial-conditions',
            label: 'GitHub',
            position: 'right',
          },
        ],
      },
      footer: {
        style: 'dark',
        links: [
          {
            title: 'Docs',
            items: [
              {
                label: 'Project overview',
                to: '/docs/intro',
              },
              {
                label: 'API Reference',
                to: '/docs/api/index_classes',
              },
            ],
          },
        ],
        copyright: `Copyright © ${new Date().getFullYear()} Initial Conditions Engine. Built with Docusaurus.`,
      },
      prism: {
        theme: prismThemes.github,
        darkTheme: prismThemes.dracula,
      },
    }),
};

export default config;
