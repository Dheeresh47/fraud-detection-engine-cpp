# Interview notes

Read the code behind each answer before using it. Say what you can defend.

## The 30-second pitch

"It's a payment fraud engine in C++ with an analyst console. Every payment gets a risk score with
named reasons. Analysts review flagged ones and the engine learns from the verdict. I also trained a
model and measured it against my rules on synthetic data: similar recall, far fewer false alarms."

## Design questions

**Why C++?** The check sits in the payment path, so I wanted the core small, fast and predictable,
and I wanted to build the data structures myself. Python trains the model because its libraries are
better for that. Java would also work well, and I'd consider it for a large team service.

**What does a payment cost?** Hash lookups plus a sliding window. Each timestamp is added and removed
once, so it is constant time on average. Network and database time would outweigh it.

**Why a deque?** Timestamps arrive roughly in order. Old ones leave from the front, new ones join at
the back, both in constant time.

**Why does only an allowed payment update the profile?** The first version saved every payment. After
one block, the attacker's device counted as the user's own. I reproduced it, wrote a test
(`blocked_device_does_not_become_trusted`), then fixed it.

**How is state restored after a restart?** By replaying stored payments in order and applying each
verdict where it was given. It is simple and exact. It gets slow with millions of rows, where
periodic snapshots would help.

**How do you prevent SQL injection?** Every value is bound to a prepared statement.

**What about security without a login?** The server binds to the loopback address, checks the Host
header against DNS rebinding, and requires JSON on writes so other sites cannot post forms to it.
A real deployment needs authentication and roles.

**How is it thread-safe?** One mutex around the engine and database connection. It is easy to reason
about and limits throughput. The next step would be splitting users across locks.

## Model questions

**Why logistic regression?** Few features, fast to run inside C++, and each weight can be explained.

**How do you avoid training/serving skew?** Training data is replayed through the C++ engine
(`tools/features.cpp`), so both use the same feature code.

**Why is precision so different?** A new IP, a new device or one large purchase adds rule points, and
risk carries over. Honest people do all of these. The model learned how much each one matters.

**Is 83% precision real?** Only for my simulation. I wrote the fraud patterns, so real fraud would be
harder. An early version put all fraud at the end of the timeline, and the model used account age as
a shortcut. I noticed it in the weights and fixed the generator.

**Why precision and recall, not accuracy?** About 2% of payments are fraud, so flagging nothing would
score 98% accuracy.

## What you would do next

Login and roles, state shared across servers, snapshots, alerts, and testing on a public real-world
dataset.
