# Повторний запит

Коли перша відповідь моделі не годиться, той самий запит шлють ще раз, дописавши з нового рядка одну з секцій:
- «uk informal» — українська репліка звернулася до кандидата на «ти»; {words} — знайдені слова через кому.
  Якщо й друга спроба на «ти», код бере свій шаблон.
- «no question» — реакція на оцінену відповідь (reaction.md) поставила кандидатові питання або попросила щось
  уточнити, а відповісти на неї кандидат не може; {words} — знайдені слова через кому («?» — знак питання).
  Якщо й друга спроба з питанням, код бере свою нейтральну фразу.
- «reproach» — репліка дорікнула кандидату («ви заплуталися», «you made a mistake»); {words} — знайдені слова.
  Якщо й друга спроба з докором, код бере свій шаблон.
- «quotes» — довга репліка (еталон, розбір бала) прийшла порожньою або обрізаною.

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

## uk quotes

Цитати бери тільки в лапки «», ніколи не в прямі лапки.

## en quotes

Quote only in single quotes, never in double quotes.
