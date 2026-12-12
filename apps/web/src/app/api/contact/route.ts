import { NextResponse } from 'next/server';

interface ContactPayload {
  name?: string;
  email?: string;
  subject?: string;
  message?: string;
}

export async function POST(req: Request) {
  try {
    const body = (await req.json()) as ContactPayload;
    const name = (body.name ?? '').trim();
    const email = (body.email ?? '').trim();
    const subject = (body.subject ?? '').trim();
    const message = (body.message ?? '').trim();

    if (!name || !email || !message) {
      return NextResponse.json(
        { ok: false, error: 'Name, email, and message are required.' },
        { status: 400 }
      );
    }

    const finalSubject = subject || `Dev Dialogue Contact from ${name}`;

    // 1. Web3Forms (access_key is bound to sych521@gmail.com in Web3Forms dashboard)
    const web3Key = process.env.WEB3FORMS_ACCESS_KEY?.trim();
    if (web3Key) {
      try {
        const w3Res = await fetch('https://api.web3forms.com/submit', {
          method: 'POST',
          headers: {
            'Content-Type': 'application/json',
            Accept: 'application/json',
          },
          body: JSON.stringify({
            access_key: web3Key,
            name,
            email,
            replyto: email,
            subject: finalSubject,
            message: `From: ${name} <${email}>\n\n${message}`,
          }),
        });
        const w3Data = (await w3Res.json().catch(() => ({}))) as {
          success?: boolean;
          message?: string;
        };
        if (w3Res.ok && w3Data.success) {
          return NextResponse.json({ ok: true, provider: 'web3forms' });
        }
        // Web3Forms free tier uses Cloudflare which can block server-side Node fetch (403);
        // let the browser submit directly to Web3Forms using the public form access key.
        if (w3Res.status === 403) {
          return NextResponse.json({ ok: false, fallbackClient: true, accessKey: web3Key });
        }
        return NextResponse.json(
          { ok: false, error: w3Data.message || `Web3Forms error (${w3Res.status})` },
          { status: 502 }
        );
      } catch {
        return NextResponse.json({ ok: false, fallbackClient: true, accessKey: web3Key });
      }
    }

    // 2. Resend API (if RESEND_API_KEY is configured)
    const resendKey = process.env.RESEND_API_KEY?.trim();
    if (resendKey) {
      const rRes = await fetch('https://api.resend.com/emails', {
        method: 'POST',
        headers: {
          Authorization: `Bearer ${resendKey}`,
          'Content-Type': 'application/json',
        },
        body: JSON.stringify({
          from: process.env.RESEND_FROM_EMAIL || 'Dev Dialogue <onboarding@resend.dev>',
          to: ['sych521@gmail.com'],
          reply_to: email,
          subject: finalSubject,
          text: `From: ${name} <${email}>\nSubject: ${finalSubject}\n\n${message}`,
        }),
      });
      if (rRes.ok) {
        return NextResponse.json({ ok: true, provider: 'resend' });
      }
      return NextResponse.json({ ok: false, error: 'Resend delivery failed.' }, { status: 502 });
    }

    return NextResponse.json(
      { ok: false, error: 'Email service key (WEB3FORMS_ACCESS_KEY) is not configured.' },
      { status: 503 }
    );
  } catch {
    return NextResponse.json({ ok: false, error: 'Invalid request payload.' }, { status: 400 });
  }
}
