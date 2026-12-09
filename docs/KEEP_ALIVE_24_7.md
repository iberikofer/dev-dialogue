# Підтримка активності 24/7 (Keep-Alive для Render та Supabase)

Цей документ описує, як зменшити холодні старти та уникнути автоматичного призупинення безкоштовних тарифів. Код застосунку не може самостійно тримати хмарні сервіси увімкненими 24/7, тому для стабільної роботи потрібен зовнішній моніторинг.

## Чому сервіси засинають

1. **Render Free Web Service** — присипляє контейнер після ~15 хвилин відсутності вхідних HTTP-запитів. Перший запит після сну триває ~30–60 секунд («холодний старт»).
2. **Supabase Free** — переводить проєкт у стан паузи (`paused`) після ~7 днів повної відсутності активності БД або API.

## Наявні ендпоінти перевірки стану (`apps/api`)

У `HealthController` доступні два публічні ендпоінти:
- `GET /api/health/ping` — легка перевірка API **без звернення до БД** (повертає `200 OK` із поточним UTC-часом).
- `GET /api/health/db` — реальна перевірка з'єднання з PostgreSQL (`db.Database.CanConnectAsync()`), яка також підтримує активність БД Supabase.

Клієнт `apps/desktop` (`ApiClient`) при запитах довше `3 с` (`WakingUpThresholdMs`) автоматично підіймає стан `isWakingUp` (у профілі/лідерборді показується повідомлення «Сервер прокидається…»), повторює `GET`-запити до 2 разів (`MaxGetRetries = 2`) із таймаутом до `90 с` (`ColdStartTimeoutMs`), а фоновий таймер кожні `30 с` оновлює `isOnline`.

---

## Варіант 1. Зовнішній монітор (рекомендовано: UptimeRobot або cron-job.org)

1. Зареєструйтесь у **UptimeRobot** або **cron-job.org** (безкоштовні плани підтримують інтервал від 5 хвилин).
2. Додайте два HTTP(S) монітори:
   - `https://<your-render-service>.onrender.com/api/health/ping` — кожні **5 хвилин** (не дає Render заснути).
   - `https://<your-render-service>.onrender.com/api/health/db` — кожні **5–15 хвилин** (або принаймні кілька разів на добу, щоб Supabase бачив активність БД і не ставив проєкт на паузу).
3. Очікуваний HTTP-код відповіді: `200`.

---

## Варіант 2. GitHub Actions за розкладом (готовий YAML-шаблон)

Якщо ви хочете тримати базу Supabase активною через GitHub Actions без зовнішніх сервісів, CI-інженер може додати такий workflow (у цьому PR workflow-файл навмисно не створюється):

```yaml
name: Keep-Alive Health Ping

on:
  schedule:
    # Щоденний пінг БД (у межах безкоштовних хвилин GitHub Actions)
    - cron: '0 */6 * * *'
  workflow_dispatch:

jobs:
  ping:
    runs-on: ubuntu-latest
    steps:
      - name: Ping API and Database
        env:
          API_BASE_URL: ${{ secrets.API_BASE_URL }}
        run: |
          set -e
          curl --fail --silent --show-error --max-time 90 "${API_BASE_URL}/api/health/ping"
          echo ""
          curl --fail --silent --show-error --max-time 90 "${API_BASE_URL}/api/health/db"
          echo ""
```

> Примітка: GitHub Actions `schedule` гарантує зручну підтримку активності Supabase (достатньо раз на кілька годин/днів), але для уникнення 15-хвилинного сну Render краще використовувати UptimeRobot / cron-job.org кожні 5 хвилин.
