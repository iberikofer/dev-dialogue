'use client';

import React from 'react';
import dynamic from 'next/dynamic';
import { usePathname } from 'next/navigation';

// Lazy-load non-landing chrome (AuthProvider, Supabase, Navbar, Footer) so '/' stays minimal
const AppChrome = dynamic(() => import('@/components/AppChrome').then((m) => m.AppChrome), {
  ssr: true,
});

export const AppShell: React.FC<{ children: React.ReactNode }> = ({ children }) => {
  const pathname = usePathname();
  const isLanding = pathname === '/';

  if (isLanding) {
    return <main className="min-h-screen w-full">{children}</main>;
  }

  return <AppChrome>{children}</AppChrome>;
};
