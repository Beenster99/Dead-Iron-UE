---
id: cb-despatcher
title: The CB despatcher
section: The estate
order: 6
keys: Caps Lock
keywords: caller, put through, put me through, back to despatch, despatcher, despatch, dispatcher, talk, speak, microphone, mic, voice, ask, question, am i close, how far, shona, push to talk, caps lock
covers: Docs/Despatcher.md
---
At any CB set (the shed's, or a cab's once the trucks have theirs, see [[cb-radio]]) you can talk to **Despatch**: Shona at the depot, who passes the jobs on.

**Hold Caps Lock** and speak, then let go, as on a real set. (Caps Lock is the default; change it in **Settings > Key bindings**, "CB: hold to talk".) Her answer comes back over the set's speaker, and on the prompt band.

Ask her about the job your team has taken, or the latest call-in if none is taken yet:

- "What is it?", "Who called it in?", "What's wrong with it?", "Can it be towed?", "Does it run?"
- "Is it on the road or in a field?", "What can they see?", "What does it pay?"
- Out on the estate: "Am I close?", "Which way?" She works out how far it is and which way from where you are, and says if you're getting closer. The more you've called the caller back, the closer her reckoning.

She only knows what the caller told her. She never knows what's actually wrong with a truck: finding that out is your job. If the caller didn't say, she'll tell you so.

## Talking to the caller

Callers have their own voices: when a job is rung in while you're at a set, you hear them. Say **"put me through to the caller"** and Shona puts you through: ask them yourself. They only know what they told her, they can't see you (they'll hear your engine once you're close), and money is for Despatch. Say **"back to Despatch"** to return to her.

The radio doesn't chat: it speaks only when you call, or when a job is rung in.

## Setting her up

Talking to her needs a microphone and an internet connection, and two keys kept only on your PC, in `AppData\Local\DeadIron\despatcher-keys.json` (the full steps are in Docs/Despatcher.md). Without them the CB works as before: call-ins, call backs and bearings.
