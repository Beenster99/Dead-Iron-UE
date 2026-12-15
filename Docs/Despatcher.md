# The despatcher on the CB

The person's idea (7 Dec 2026): an AI despatcher you talk to on the CB. The plan they agreed is the Claude
Doc "Dead Iron UE: AI despatcher on the CB plan"; its Decisions are followed here: a Scottish woman in her
thirties, brusque and succinct; a mappable talk key (T unless T is taken); speech only; no unprompted chatter;
a spend limit in ElevenLabs credits.

## A call

1. Hold **Caps Lock** (`EDIKey::Talk`; T is four-wheel drive in the seat and the keys round it are taken) at a
   set: the shed's, or any cab's (`UDIDirectorSubsystem::AtSet`). The microphone records (`FDIDespatchMic`, the
   AudioCapture plugin), up to `limits.talkSeconds`.
2. Let go: the recording goes up to the host as 16 kHz mu-law (`CBVoice MuLaw`), 2 KB at a time at about 48 KB a
   second (`UDIRadioHands::ServerTalkChunk`, `ServerTalkEnd`). Everyone else at a set hears it as it was said.
   The host's line (`FDIDespatcher`, owned by `UDIDirectorSubsystem`) sends it to ElevenLabs speech to text
   (`scribe_v1`), and the words show on everyone's prompt band.
3. `UDIDirectorSubsystem::HostDespatch` picks the job
   (the newest the team has taken, else the newest live call-in), builds its **fact sheet**, works out the
   asker's **position** against it, and her **scripted** answer, and sends them back.
4. With a Claude key, the AI words the reply from the rules, the sheet and the position
   (`Despatcher::System`, `Turn`). `Despatcher::Check` keeps a reply only if it is short, stays in the
   world (no AI, game, keys or screens) and names no fault the sheet doesn't; otherwise, and with no key, no
   connection or a declined request, her scripted line is used.
5. ElevenLabs speaks it in her voice (`voice.id`, PCM at 16 kHz). The host sends it as mu-law to **every player
   at a set** (`UDIRadioHands::HostVoice`, `ClientVoice`), and each puts it through their own set with `CBFilter`
   (narrow band, drive, static that grows with their distance from the yard, `UDIDirectorSubsystem::WeakAt`, the
   squelch's click and tail) and plays it. Her words show on everyone's prompt band too.

## Co-op (one channel for the team)

The person, 2026-12-15: "we need to fix the coop players hearing and being able to speak to the dispatcher".
Until then each player's own machine did the talking with its own keys, so a guest (with no keys) could neither
ask nor hear. Now the host's PC runs the one line: its keys, its credits, one conversation at a time (the
channel is busy from a question until her answer has played out everywhere; `ADIRadioState::LineState`,
`LineBusy` tell every machine before its mic opens). A guest needs only a microphone. A call-in, a call back's
answer and Despatch's call to a cab are spoken once on the host and sent to every set the same way, so a voice
costs its credits once however many are listening. Who is put through to a caller is kept per player.

## What keeps her honest

- **The sheet** (`Despatcher::SheetFor`) holds only what a caller would know: who rang, the job in their
  words, what they said when they rang, what the truck looks like, whether it rolls and runs, how it sits,
  a wreck's lie, the clues already given on call backs, the pay now. It never reads the deal's condition, so
  the hidden fault cannot be on it; SimTest/Despatcher builds every type, truck, spot and lie with each of its
  conditions and proves the sheet is the same whatever the condition.
- **The game does the sums** (`Despatcher::Fix`): distance and direction from the asker, a little off as a
  person reads a map and less so after each call back, the nearest named landmark, and closer or further
  than when they last asked. The AI is told to use them as given.
- **Vehicles are "it"**, and she never decides pay or deadlines.

## Keys (on the host's PC only, never in the repository)

`%LOCALAPPDATA%\DeadIron\despatcher-keys.json`:

```json
{ "elevenlabs": "your ElevenLabs key", "anthropic": "your Claude API key", "sessionCredits": 3000 }
```

or the `ELEVENLABS_API_KEY` and `ANTHROPIC_API_KEY` environment variables. The ElevenLabs key needs Text to
Speech, Speech to Text and Voices (read). The Claude key comes from the Anthropic Console, with its own
monthly spend limit. With no ElevenLabs key the talk key only says the line isn't set up; with no Claude key
she answers with her scripted lines (still spoken).

## Cost

Measured 7 Dec 2026: an 81-character reply cost 16 ElevenLabs credits on `eleven_flash_v2_5`. The game adds
the real `Character-Cost` of each reply and a small amount per second heard, and stops talking for the
session at `sessionCredits` (3,000 by default: roughly 80 to 100 questions). The AI's model and effort are
`ai.model` and `ai.effort` in Data/Radio/despatcher.json (Claude Opus 5.5 at low effort; a cheaper model,
such as `claude-haiku-5-5`, is one line to change).

## Callers

Each caller in Data/Radio/lines.json has an ElevenLabs voice of their own and a line on who they are
(despatcher.json `callers`; eight voices shared by twelve callers, none of them Despatch's). A call-in, and a
call back's answer, is spoken in the caller's voice (Despatch's call to a cab in hers) to whoever is at a set
when it comes in (about 35 credits
a call-in), if the set is free and there are credits; it is never spoken unasked otherwise.

Say "put me through to the caller" (or "let me talk to them"): Despatch says she's putting you through, and
from then on the caller answers, in their own voice, from the same fact sheet in the first person
(`callerRules`, `CallerSystem`), in the mood the job gives them (`jobs.*.mood`). They can't see you: they
only hear your engine once you're within `Despatcher::CallerHears` (400 m), and get no distances. Money is
for Despatch. "Back to Despatch" (or 90 s with nothing said) returns you to her.

## Not yet

Replies kept and reused to save credits.

## Checks

SimTest/Despatcher (`despatcher_test`): despatcher.json has words for every job type, truck, spot, lie and
condition; every sheet, and none holds the fault; "am I close?" is true to within the stated rounding and
tracks closer and further; scripted answers to typed questions (in place of the microphone); the checks on
an AI reply; the session limit; every caller's voice, put through and back, what a caller can hear; the CB filter, the microphone's conversion, the .wav and mu-law there and back.
