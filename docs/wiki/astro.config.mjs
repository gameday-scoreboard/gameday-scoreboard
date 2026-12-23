// @ts-check
import { defineConfig } from 'astro/config';
import starlight from '@astrojs/starlight';

export default defineConfig({
	site: 'https://docs.gameday-scoreboard.com',
	// Pages that moved or went away, so links to the old address still land
	// somewhere useful. The Score ticker page left when the ticker's other
	// games' scores became its only remaining part.
	redirects: {
		'/using/score-ticker/': '/using/ticker/#other-games-scores',
	},
	integrations: [
		starlight({
			title: 'Game Day Scoreboard',
			description:
				'How to set up, use and build the Game Day Scoreboard, an LED scoreboard that follows your teams live and shows the planes overhead, the weather and more between games.',
			logo: { src: './src/assets/logo.svg', replacesTitle: false },
			favicon: '/favicon.svg',
			social: [
				{
					icon: 'github',
					label: 'GitHub',
					href: 'https://github.com/gameday-scoreboard/gameday-scoreboard',
				},
				{ icon: 'discord', label: 'Discord', href: 'https://discord.gg/zvCpKDwKab' },
			],
			editLink: {
				baseUrl: 'https://github.com/gameday-scoreboard/gameday-scoreboard/edit/dev/docs/wiki/',
			},
			lastUpdated: true,
			head: [
				{ tag: 'meta', attrs: { property: 'og:site_name', content: 'Game Day Scoreboard' } },
				{ tag: 'meta', attrs: { property: 'og:type', content: 'website' } },
				{ tag: 'meta', attrs: { property: 'og:image', content: 'https://docs.gameday-scoreboard.com/og.jpg' } },
				{ tag: 'meta', attrs: { name: 'twitter:card', content: 'summary_large_image' } },
				{ tag: 'meta', attrs: { name: 'twitter:site', content: '@GameDayScore' } },
			],
			customCss: ['./src/styles/custom.css'],
			sidebar: [
				{ label: 'Get started', items: [{ autogenerate: { directory: 'get-started' } }] },
				{ label: 'Using your scoreboard', items: [{ autogenerate: { directory: 'using' } }] },
				{ label: 'Help', items: [{ autogenerate: { directory: 'help' } }] },
				{ label: 'DIY', items: [{ autogenerate: { directory: 'diy' } }] },
				{ label: "What's new", link: '/changelog/' },
			],
		}),
	],
});
