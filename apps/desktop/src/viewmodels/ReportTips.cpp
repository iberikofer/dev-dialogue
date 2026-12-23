#include "viewmodels/ReportTips.hpp"

#include <QString>
#include <QStringList>

namespace devdialogue::viewmodels {

QVariantMap reportTips(bool uk) {
    const auto t = [uk](const char* ukText, const char* enText) { return QString::fromUtf8(uk ? ukText : enText); };
    const auto criterion = [](const QString& name, const QString& tip) {
        return QVariantMap{{QStringLiteral("name"), name}, {QStringLiteral("tip"), tip}};
    };

    const QVariantMap titles{
        {QStringLiteral("study"), t("Що підтягнути", "What to study next")},
        {QStringLiteral("answer"), t("Як відповідати", "How to answer")},
        {QStringLiteral("behaviour"), t("Поведінка на співбесіді", "During the interview")},
        {QStringLiteral("preparation"), t("Підготовка", "Preparation")},
    };
    const QVariantMap criteria{
        {QStringLiteral("accuracy"),
         criterion(t("Точність", "Accuracy"),
                   t("Перевіряйте факти: краще сказати менше, але правильно. Не впевнені — так і скажіть.",
                     "Check your facts: say less, but say it right. If unsure, say so."))},
        {QStringLiteral("completeness"),
         criterion(t("Повнота", "Completeness"),
                   t("Покрийте головне: що це, навіщо, як працює, приклад. Перед кінцем спитайте себе, чого бракує.",
                     "Cover the core: what it is, why, how it works, an example. Before you finish, ask yourself what's missing."))},
        {QStringLiteral("terminology"),
         criterion(t("Термінологія", "Terminology"),
                   t("Називайте речі точними термінами вашої галузі, а не «ця штука».",
                     "Use the exact terms of your field, not “that thing”."))},
        {QStringLiteral("clarity"),
         criterion(t("Ясність", "Clarity"),
                   t("Почніть з відповіді в одне речення, потім деталі. Говоріть по пунктах, без повторів.",
                     "Start with a one-sentence answer, then details. Go point by point, no repeats."))},
    };
    const QStringList behaviour{
        t("Говоріть трохи повільніше, ніж зазвичай. Перед відповіддю зробіть паузу на 1–2 секунди: так ви не перебиватимете інтерв'юера.",
          "Speak a little slower than usual. Pause for 1–2 seconds before you answer so you don't talk over the interviewer."),
        t("Перш ніж розв'язувати задачу, поставте уточнювальні запитання. Перекажіть умову своїми словами, уточніть вхідні дані й граничні випадки.",
          "Ask clarifying questions before you solve a task. Restate it in your own words; check inputs and edge cases."),
        t("Міркуйте вголос: які варіанти розглядаєте і чому відкидаєте. Так інтерв'юер бачить хід думок і може підказати.",
          "Think out loud: say which options you weigh and why you drop them, so the interviewer can follow and give a hint."),
        t("Не знаєте відповіді — скажіть чесно й поміркуйте: «Я з цим не працював, але припускаю, що…». Не видавайте здогадку за факт.",
          "If you don't know, say so and reason on: “I haven't used it, but I'd guess…”. Don't pass a guess off as fact."),
        t("Застрягли — не мовчіть. Скажіть, де саме проблема, і попросіть підказку.",
          "Stuck? Don't go silent. Say where exactly you're stuck and ask for a hint."),
        t("Спершу коротка відповідь, потім деталі. Про досвід розповідайте так: ситуація, завдання, ваші дії, результат.",
          "Short answer first, then details. For experience: situation, task, your actions, result."),
        t("Помітили свою помилку — скажіть і виправте. Помилку, яку ви знайшли самі, оцінюють краще.",
          "Spotted your own mistake? Say so and fix it. A mistake you catch yourself counts in your favour."),
        t("Коли говорите, дивіться в камеру, а не на обличчя на екрані.",
          "Look at the camera when you speak, not at the face on the screen."),
    };
    const QStringList preparation{
        t("Охайний одяг у стилі smart casual, однотонний, спокійних кольорів. Без строкатих візерунків і дрібної смужки: на камері вони мерехтять.",
          "Neat smart-casual clothes in plain, calm colours. Avoid busy patterns and thin stripes: they flicker on camera."),
        t("Камера на рівні очей, світло спереду, нейтральний фон.",
          "Camera at eye level, light in front of you, a plain background."),
        t("Тихе місце й навушники з мікрофоном.",
          "A quiet place and a headset with a mic."),
        t("Заздалегідь перевірте камеру, мікрофон, інтернет і застосунок для дзвінка. За день зробіть тестовий дзвінок.",
          "Check camera, mic, internet and the call app in advance. Do a test call the day before."),
        t("Зарядіть ноутбук, вимкніть сповіщення, закрийте зайві програми.",
          "Charge the laptop, turn off notifications, close other apps."),
        t("Під'єднайтеся за 5 хвилин до початку, в офіс приходьте за 10. Запізнюєтесь — попередьте рекрутера.",
          "Join 5 minutes early; come to an office 10 minutes early. Running late? Warn the recruiter."),
        t("Дізнайтеся про компанію й вакансію, підготуйте кілька запитань.",
          "Read up on the company and the role; prepare a few questions."),
        t("Тримайте поруч резюме, нотатки, ручку й воду, поза кадром.",
          "Keep your CV, notes, a pen and water nearby, out of frame."),
    };

    return {
        {QStringLiteral("titles"), titles},
        {QStringLiteral("criteria"), criteria},
        {QStringLiteral("behaviour"), behaviour},
        {QStringLiteral("preparation"), preparation},
    };
}

} // namespace devdialogue::viewmodels
