import Link from '@docusaurus/Link';
import Heading from '@theme/Heading';
import styles from './styles.module.css';

const FeatureList = [
  {
    number: '01',
    title: 'Project overview',
    description: 'Get oriented with the engine, its major systems, and the documentation.',
    to: '/docs/intro',
  },
  {
    number: '02',
    title: 'ECS architecture',
    description: 'Explore the entity pool, sparse-dense component storage, and query model.',
    to: '/docs/CoreModules/ECS',
  },
  {
    number: '03',
    title: 'Terrain streaming',
    description: 'See how terrain tiles move from background disk reads to GPU textures.',
    to: '/docs/EnvironmentalSystems/TerrainStreamer',
  },
  {
    number: '04',
    title: 'World coordinates',
    description: 'Read about the coordinate conventions behind terrain and world-space systems.',
    to: '/docs/EnvironmentalSystems/WorldCoords',
  },
  {
    number: '05',
    title: 'Renderer design',
    description: 'Review the backend-boundary decision and the OpenGL-to-Vulkan roadmap.',
    to: '/docs/loose-documents/ADR-001-renderer-backend-boundary',
  },
  {
    number: '06',
    title: 'C++ API reference',
    description: 'Browse generated class, namespace, and source-file documentation.',
    to: '/docs/api/index_classes',
  },
];

function Feature({number, title, description, to}) {
  return (
    <Link className={styles.featureCard} to={to}>
      <span className={styles.featureNumber} aria-hidden="true">{number}</span>
      <Heading as="h3" className={styles.featureTitle}>{title}</Heading>
      <p className={styles.featureDescription}>{description}</p>
      <span className={styles.featureAction}>
        Explore <span aria-hidden="true">→</span>
      </span>
    </Link>
  );
}

export default function HomepageFeatures() {
  return (
    <section className={styles.features}>
      <div className="container">
        <div className={styles.sectionHeading}>
          <p className={styles.sectionEyebrow}>DOCUMENTATION</p>
          <Heading as="h2">Explore the engine</Heading>
          <p>Start with the project overview or jump straight into a system.</p>
        </div>
        <div className={styles.featureGrid}>
          {FeatureList.map((feature) => (
            <Feature key={feature.number} {...feature} />
          ))}
        </div>
      </div>
    </section>
  );
}
