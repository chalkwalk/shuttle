// SPDX-License-Identifier: MIT
import type { ReactNode } from 'react';
import Link from '@docusaurus/Link';
import Layout from '@theme/Layout';
import styles from './index.module.css';

const features = [
  {
    title: 'Start from nothing',
    body: 'Record phrases live, set generators going and play them against each other: a piece built and changed on the bar, with no laptop and mostly without looking at the screen.',
  },
  {
    title: 'Five tracks of modules',
    body: 'Each track a chain of loadable modules: sequencers and generators, synth engines, effects. Swap them while it plays, save them with the song, write your own in C or C++.',
  },
  {
    title: 'One way to do each thing',
    body: 'Gestures that combine, learned once. States and scenes, a looper on the AUX input, BACK for any mistake, songs cued and cut to on the bar.',
  },
];

const screens = [
  { src: '/img/screens/splash.png', caption: 'Starting, on Hako' },
  { src: '/img/screens/playing.png', caption: 'A song playing: track 3, its sequencer' },
  { src: '/img/screens/tracks.png', caption: 'The SET face: all five tracks' },
];

export default function Home(): ReactNode {
  return (
    <Layout description="Shuttle: a five-track instrument for the Sonicware ELZ_1, an app for Hako. Unofficial.">
      <header className={styles.hero}>
        <img className={styles.word} src="/img/shuttle.png" alt="Shuttle" />
        <p className={styles.tagline}>a five-track instrument for the Sonicware ELZ_1</p>
        <p className={styles.small}>An app for Hako. Unofficial: not by, affiliated with or supported by Sonicware.</p>
        <div className={styles.buttons}>
          <Link className="button button--primary button--lg" href="pathname:///try/">Try it in a browser</Link>
          <Link className="button button--secondary button--lg" to="/docs/install">Put it on my ELZ_1</Link>
        </div>
      </header>
      <section className={styles.screens}>
        {screens.map((s) => (
          <figure key={s.src}>
            <img src={s.src} alt={s.caption} width={240} height={320} />
            <figcaption>{s.caption}</figcaption>
          </figure>
        ))}
      </section>
      <main className={styles.features}>
        {features.map((f) => (
          <div key={f.title}>
            <h3>{f.title}</h3>
            <p>{f.body}</p>
          </div>
        ))}
      </main>
    </Layout>
  );
}
