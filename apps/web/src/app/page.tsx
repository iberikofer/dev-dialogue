import dynamic from 'next/dynamic';

const StudioSceneCanvas = dynamic(
  () => import('@/components/studio3d/StudioSceneCanvas').then((m) => m.StudioSceneCanvas),
  {
    ssr: false,
    loading: () => <div className="fixed inset-0 bg-[#080b12]" />,
  }
);

export default function Home() {
  return <StudioSceneCanvas />;
}
