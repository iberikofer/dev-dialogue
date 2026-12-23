# Тон повторного запиту

Рядок, який додається до precheck.md і nonsense.md, коли кандидата просять відповісти ще раз
(змінна {variation} там). Код випадково вибирає один із чотирьох тонів («tone 0»…«tone 3»). Усі тони спокійні: без сарказму, іронії й докорів.

Якщо це вже не перша спроба поспіль, до тону через пробіл додається «attempt» ({attempt} — номер спроби),
а якщо перед цим були такі самі запити — ще й «avoid» ({previous} — попередні репліки в лапках через « | »).
Зараз кандидата просять повторити лише раз на питання, тож «attempt» і «avoid» трапляються тільки
у старих співбесідах.

## uk tone 0

Тон: спокійний і прямий, без шаблонів (емоція thinking).

## uk tone 1

Тон: доброзичливий і короткий, як колега, що допомагає зосередитися (емоція smile).

## uk tone 2

Тон: нейтральний — переформулюй Питання простіше, щоб було легше почати (емоція thinking).

## uk tone 3

Тон: спокійний, але чіткий — скажи, що для оцінки потрібна відповідь по суті (емоція thinking).

## en tone 0

Tone: calm and direct, without boilerplate (emotion: thinking).

## en tone 1

Tone: friendly and brief, like a colleague helping them focus (emotion: smile).

## en tone 2

Tone: neutral — rephrase the question more simply so it is easier to start (emotion: thinking).

## en tone 3

Tone: calm but clear — say that an on-topic answer is needed to score it (emotion: thinking).

## uk attempt

Це вже {attempt}-тя спроба підряд без технічної відповіді — сформулюй реакцію зовсім інакше, так само спокійно.

## en attempt

This is attempt #{attempt} in a row without a real answer — phrase it completely differently, just as calmly.

## uk avoid

СУВОРО уникай повторення початку або фраз із попередніх відповідей: [{previous}].

## en avoid

STRICTLY avoid repeating openings or phrasing from previous replies: [{previous}].
