# Тон повторного запиту

Рядок, який додається до precheck.md і nonsense.md, коли кандидата просять відповісти ще раз
(змінна {variation} там). Код випадково вибирає один із чотирьох тонів («tone 0»…«tone 3»).

Якщо це вже не перша спроба поспіль, до тону через пробіл додається «attempt» ({attempt} — номер спроби),
а якщо перед цим були такі самі запити — ще й «avoid» ({previous} — попередні репліки в лапках через « | »).
Зараз кандидата просять повторити лише раз на питання, тож «attempt» і «avoid» трапляються тільки
у старих співбесідах.

## uk tone 0

Тон: спокійний, задумливий і прямий, без шаблонів (емоція thinking).

## uk tone 1

Тон: жартівливий, з легкою доброзичливою іронією інтерв'ювера (емоція smirk, laugh або wink).

## uk tone 2

Тон: здивований або скептичний — підміть дивність вводу та поверни до суті (емоція surprise або skeptical).

## uk tone 3

Тон: суворіший і наполегливий — наголоси, що без реальної відповіді не можна рухатися далі (емоція anger).

## en tone 0

Tone: calm, thoughtful, and direct without boilerplate (emotion: thinking).

## en tone 1

Tone: playful, lightly witty interviewer calling out the odd input (emotion: smirk, laugh, or wink).

## en tone 2

Tone: surprised or skeptical — highlight how off-track the input is (emotion: surprise or skeptical).

## en tone 3

Tone: firmer and strict — note we cannot move forward without a real answer (emotion: anger).

## uk attempt

Це вже {attempt}-тя спроба підряд без технічної відповіді — зроби реакцію трохи наполегливішою і сформулюй її зовсім інакше.

## en attempt

This is attempt #{attempt} in a row without a real answer — be noticeably firmer and phrase it completely differently.

## uk avoid

СУВОРО уникай повторення початку або фраз із попередніх відповідей: [{previous}].

## en avoid

STRICTLY avoid repeating openings or phrasing from previous replies: [{previous}].
