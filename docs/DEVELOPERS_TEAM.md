# Development Team · Команда розробників

Dev Dialogue is developed by a four-person student software engineering team from **Vinnytsia National Technical University (VNTU, IPZ FITKI)**.

Together, the team designs, builds, and maintains all three pillars of the project:
- **Desktop Client (`apps/desktop`)** — Native C++20 / Qt 6 (QML) application with offline LLM support, 3D interviewer avatar, voice I/O, encrypted SQLite (SQLCipher AES-256) storage, and Windows installer releases.
- **Backend API (`apps/api`)** — ASP.NET Core (.NET 9) REST API for interview orchestration, scoring, question banks, cloud authentication, and leaderboards.
- **Web Showcase (`apps/web`)** — Next.js interactive 3D studio landing experience built with Three.js, localized in Ukrainian and English.

---

## Team Members

### 1. Yaroslav Sych

- **Role:** Team Lead · Documentation (`Тім лід · Документація`)
- **Email:** [yaroslav.sych.official@gmail.com](mailto:yaroslav.sych.official@gmail.com)
- **GitHub:** [github.com/iberikofer](https://github.com/iberikofer)
- **Responsibilities & Contributions:**
  - Defines product vision, feature specifications, and release milestones across Desktop, API, and Web.
  - Coordinates cross-team development, pull-request reviews, QA verification, and practical/theoretical support across every subsystem.
  - Authored project documentation (`README.md`, quickstart guides, and team docs) and led the interactive 3D Web Showcase (`StudioSceneCanvas`, authors gallery wall, eco/full lighting modes, EN/UK i18n, 3D contact phone, FAQ book sync, and startup performance optimizations).

---

### 2. Oleksandr Koval

- **Role:** AI · 3D (`ШІ · 3D`)
- **Email:** [oleksandr.kov.dm@gmail.com](mailto:oleksandr.kov.dm@gmail.com)
- **GitHub:** [github.com/oleksandkov](https://github.com/oleksandkov)
- **Responsibilities & Contributions:**
  - Designs and integrates the AI interview pipeline and 3D interviewer avatar experience (`interviewer.glb` playback, lip/clip states, and studio presentation).
  - Contributed to the interactive 3D studio scene architecture, UI upgrades, and repository integration/PR curation across Web and Desktop milestones.

---

### 3. Rudenko Danyil

- **Role:** Backend · Architecture (`Бекенд · Архітектура`)
- **Email:** [twnckc@gmail.com](mailto:twnckc@gmail.com)
- **GitHub:** [github.com/DidoraRudenko](https://github.com/DidoraRudenko)
- **Responsibilities & Contributions:**
  - Architects the ASP.NET Core (.NET 9) backend, cloud authentication & remember-me session flows, leaderboard endpoints, and backwards-compatible database migrations.
  - Built local/cloud data persistence with SQLCipher AES-256 + Windows DPAPI (`Qt6Keychain`), profile storage isolation, and CMake/GoogleTest/MockHttpServer test infrastructure.
  - Implemented Desktop practice & retention modules (Interview Preparation, Flashcards, Bilingual Study Plan, Daily Question, Achievements, Blitz & Term Debug mini-games) and Windows CI/installer runtime packaging.

---

### 4. Kaplanskyi Vitalii

- **Role:** UI/UX · Web / Desktop (`UI/UX · Веб/Десктоп`)
- **Email:** [peakmartial0@gmail.com](mailto:peakmartial0@gmail.com)
- **GitHub:** [github.com/immmn](https://github.com/immmn)
- **Responsibilities & Contributions:**
  - Leads the Qt 6 Desktop (QML) UI/UX, responsive interview room layout, voice status indicators, subtitle timing, and bilingual printable PDF report redesign.
  - Implemented core API interview intelligence & scoring refinements: Frontend question banks, anti-repetition topic/history filtering, structured 4-criteria evaluation, and natural follow-up/feedback phrasing.
  - Shapes the visual design system across both the Desktop client and the Next.js Web frontend.

