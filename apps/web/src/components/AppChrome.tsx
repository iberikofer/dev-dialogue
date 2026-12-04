'use client';

import React from 'react';
import { Navbar } from '@/components/Navbar';
import { BackendStatusBanner } from '@/components/BackendStatusBanner';
import { Footer } from '@/components/Footer';
import { AuthProvider } from '@/components/AuthProvider';

export const AppChrome: React.FC<{ children: React.ReactNode }> = ({ children }) => {
  return (
    <AuthProvider>
      <Navbar />
      <BackendStatusBanner />
      <main className="flex-1">{children}</main>
      <Footer />
    </AuthProvider>
  );
};

