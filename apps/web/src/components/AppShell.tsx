'use client';

import React from 'react';
import { usePathname } from 'next/navigation';
import { Navbar } from '@/components/Navbar';
import { BackendStatusBanner } from '@/components/BackendStatusBanner';
import { Footer } from '@/components/Footer';
import { AuthProvider } from '@/components/AuthProvider';

export const AppShell: React.FC<{ children: React.ReactNode }> = ({ children }) => {
  const pathname = usePathname();
  const isLanding = pathname === '/';

  if (isLanding) {
    return <main className="min-h-screen w-full">{children}</main>;
  }

  return (
    <AuthProvider>
      <Navbar />
      <BackendStatusBanner />
      <main className="flex-1">{children}</main>
      <Footer />
    </AuthProvider>
  );
};
