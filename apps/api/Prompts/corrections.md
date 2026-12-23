# Повторний запит

Коли перша відповідь моделі не годиться, той самий запит шлють ще раз, дописавши з нового рядка одну з секцій:
- «uk informal» — українська репліка звернулася до кандидата на «ти»; {words} — знайдені слова через кому.
  Якщо й друга спроба на «ти», код бере свій шаблон.
- «no question» — реакція на оцінену відповідь (reaction.md) поставила кандидатові питання або попросила щось
  уточнити, а відповісти на неї кандидат не може; {words} — знайдені слова через кому («?» — знак питання).
  Якщо й друга спроба з питанням, код бере свою нейтральну фразу.
- «reproach» — репліка дорікнула кандидату («ви заплуталися», «you made a mistake»); {words} — знайдені слова.
  Якщо й друга спроба з докором, код бере свій шаблон.
- «not wrong» — реакція на відповідь з балом 60+ назвала її хибною («це не так», «не зовсім так»), хоча
  твердження кандидата вірне, просто неповне; {words} — знайдені слова. Друга спроба лишається як є.
- «name gap» — реакція на відповідь з балом 70+ тільки переказала факт: не сказала ні однією з форм «gaps»
  з reaction.md, чого бракує, ні (від 85 балів) «nothing missing», що все є; {gap} — ця сама форма,
  {complete} — для балу 85+ секція «name gap complete» з фразою {nothing}, нижче 85 порожня.
  Друга спроба береться, тільки якщо в ній це є, інакше лишається перша.
- «mixed script» — у слові змішано кирилицю й латиницю («Hук»), і код не зміг це виправити сам; {words} — ці слова.
  Якщо й друга спроба така, лишається перша.
- «code block» — довга репліка (еталон, розбір) вписала код у речення, а не окремим блоком. Якщо й друга спроба така,
  лишається перша, а речення з кодом код прибирає.
- «quotes» — репліка прийшла порожньою або обрізаною (часто через прямі лапки всередині JSON).
- «missing example» — питання просило навести приклад, у відповіді його нема, а реакція чи пояснення бала
  (reaction.md, explanation.md) про це не сказали. Друга спроба береться, тільки якщо в ній про приклад сказано.
- «voice quote» — відповідь продиктована голосом, а репліка процитувала її слова; {words} — ці цитати.
  Якщо й друга спроба цитує, код бере свій шаблон без слів кандидата.

На фразу «Напиши заново тільки на «ви»» спирається тестовий фейк Ollama (InterviewTestHost.cs).

## uk informal

У попередній спробі ти звернувся до кандидата на «ти» ({words}). Це помилка. Напиши заново тільки на «ви»: ви, вас, вам, ваш, «розкажіть», «поясніть», «спробуйте».

## uk no question

У попередній спробі ти запитав кандидата або попросив щось уточнити ({words}). Відповісти на це кандидат не може: після реакції він тільки переходить далі. Напиши заново без жодного питання і прохання. Чого бракувало — скажи як факт.

## en no question

In the previous attempt you asked the candidate something or asked them to clarify ({words}). They can't answer that: after the reaction they only move on. Write it again with no question and no request. State what was missing as a fact.

## uk reproach

У попередній спробі ти дорікнув кандидату ({words}). Так не можна: напиши заново без докорів, одруківок і розмовних слів не помічай, говори тільки про суть.

## en reproach

In the previous attempt you reproached the candidate ({words}). Don't: write it again without reproach, ignore typos and casual words, talk only about the substance.

## uk not wrong

У попередній спробі ти назвав хибним те, що кандидат сказав вірно ({words}). Неповне — не те саме, що неправильне. Напиши заново: вірне у відповіді не заперечуй, а скажи як факт, чого саме бракує.

## en not wrong

In the previous attempt you called wrong what the candidate said correctly ({words}). Incomplete is not wrong. Write it again: don't deny what is true in the answer, state as a fact what exactly is missing.

## uk name gap

У попередній спробі ти лише переказав факт, а не сказав, чого бракує у відповіді. Напиши заново і скажи, чого бракує: одну найважливішу думку, якої справді немає у відповіді, за формою «{gap}» {complete}

## en name gap

In the previous attempt you only retold a fact and didn't say what the answer lacks. Write it again and say what is missing: the one most important point that really is not in the answer, in the form "{gap}" {complete}

## uk name gap complete

Якщо у відповіді є все головне, скажи «{nothing}»

## en name gap complete

If the answer has everything important, say "{nothing}"

## uk mixed script

У попередній спробі в словах змішано кирилицю й латиницю ({words}). Напиши заново: українські слова тільки кирилицею, назви з коду (useEffect, ref) латиницею як у коді.

## en mixed script

In the previous attempt some words mix Cyrillic and Latin letters ({words}). Write it again: every word in Latin letters only.

## uk code block

У попередній спробі код був усередині речень. Код пиши тільки окремим блоком між ``` у самому кінці, після всіх абзаців; у реченнях коду не має бути.

## en code block

In the previous attempt the code was inside the sentences. Put code only in a separate block between ``` at the very end, after all paragraphs; no code inside sentences.

## uk quotes

Цитати бери тільки в лапки «», ніколи не в прямі лапки.

## en quotes

Quote only in single quotes, never in double quotes.

## uk missing example

Питання просило навести приклад, а у відповіді кандидата прикладу немає. Напиши заново: головна прогалина — відсутній приклад, скажи про це першим, а потім, якщо є місце, про інше.

## en missing example

The question asked for an example, and the candidate's answer has no example. Write it again: the main gap is the missing example, say it first, then anything else if there is room.

## uk voice quote

У попередній спробі ти процитував слова кандидата ({words}). Відповідь продиктована голосом, розпізнавач міг їх спотворити: напиши заново, не цитуючи і не повторюючи слів кандидата, своїми словами і з правильними термінами.

## en voice quote

In the previous attempt you quoted the candidate's words ({words}). The answer was dictated and speech recognition may have garbled them: write it again without quoting or repeating the candidate's words, in your own words with the correct terms.
