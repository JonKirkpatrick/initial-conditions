import Link from '@docusaurus/Link';
import useDocusaurusContext from '@docusaurus/useDocusaurusContext';
import useBaseUrl from '@docusaurus/useBaseUrl';
import Layout from '@theme/Layout';
import HomepageFeatures from '@site/src/components/HomepageFeatures';

import Heading from '@theme/Heading';
import styles from './index.module.css';

function HomepageHeader() {
  const {siteConfig} = useDocusaurusContext();
  const logoUrl = useBaseUrl('/img/Mohawk_Character.png');

  return (
    <header className={styles.heroBanner}>
      <div className="container">
        <div className={styles.heroHeaderContent}>
          <img
            src={logoUrl}
            alt="Initial Conditions Engine character"
            className={styles.heroLogo}
          />
          <div className={styles.heroText}>
            <p className={styles.eyebrow}>ENGINEERING DOCUMENTATION</p>
            <Heading as="h1" className={styles.heroTitle}>
              Initial Conditions Engine
            </Heading>
            <p className={styles.heroSubtitle}>{siteConfig.tagline}</p>
            <div className={styles.heroActions}>
              <Link className="button button--primary button--lg" to="/docs/intro">
                Explore the docs
              </Link>
              <Link className="button button--secondary button--lg" to="/docs/api/index_classes">
                C++ API reference
              </Link>
            </div>
          </div>
        </div>
      </div>
    </header>
  );
}

export default function Home() {
  return (
    <Layout
      title="Documentation"
      description="Technical documentation for the Initial Conditions Engine, a C++23 game engine exploring real-time rendering, terrain, and simulation.">
      <HomepageHeader />
      <main>
        <HomepageFeatures />
      </main>
    </Layout>
  );
}
