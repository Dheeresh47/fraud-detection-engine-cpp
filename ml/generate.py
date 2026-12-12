"""Synthetic payment data with known fraud, for training and measuring.

Honest customers behave imperfectly on purpose (new phones, travel, big purchases, shared family
tablets) and some fraud is deliberately quiet, so that neither the rules nor the model can score
perfectly.
"""
import random
from collections import namedtuple

Payment = namedtuple("Payment", "user device ip amount time scenario")

START = 1_750_000_000
DAY = 86_400
USERS = 3_000


def generate(seed, users=USERS):
    rng = random.Random(seed)
    address = lambda: f"{rng.randint(11, 223)}.{rng.randint(0, 255)}.{rng.randint(0, 255)}.{rng.randint(1, 254)}"
    rows = []
    profiles = {}
    paid_at = {}  # when each user's honest payments happen, so fraud can be placed among them

    for user in range(1, users + 1):
        spend = rng.lognormvariate(7.3, 0.8)  # typical payment: about Rs 1,500
        device, ip = f"dev-{user}", address()
        if user % 40 == 0:
            device = profiles[user - 1][0]  # a family sharing one tablet: legitimate
        profiles[user] = (device, ip, spend)

        when = START + rng.randint(0, 10 * DAY)
        for _ in range(rng.randint(4, 20)):
            when += rng.randint(3_600, 5 * DAY)
            if rng.random() < 0.004:
                device = f"dev-{user}-new{rng.randint(1, 10**6)}"  # bought a new phone
            here = address() if rng.random() < 0.08 else ip  # travelling or on mobile data
            amount = spend * rng.lognormvariate(0, 0.5)
            if rng.random() < 0.02:
                amount *= rng.uniform(4, 25)  # a genuine big purchase
            rows.append(Payment(user, device, here, max(1, int(amount)), when, "legit"))
            paid_at.setdefault(user, []).append(when)
            if rng.random() < 0.03:  # a burst of small genuine payments, e.g. splitting a bill
                for i in range(rng.randint(2, 4)):
                    rows.append(Payment(user, device, here, rng.randint(50, 600), when + 20 * (i + 1), "legit"))

    def during(user):
        """A moment inside the user's own history. Putting all fraud at the end would let a model
        learn "long history means fraud", which is an accident of the simulation."""
        times = paid_at[user]
        return rng.randint(times[2], times[-1])

    victims = rng.sample(range(1, users + 1), int(users * 0.11))
    takeovers, testing, mules = victims[: len(victims) // 2], victims[len(victims) // 2 :][:60], victims[-100:]

    for user in takeovers:
        _, ip, spend = profiles[user]
        when = during(user)
        device = f"thief-{user}"
        here = address() if rng.random() < 0.85 else ip
        quiet = rng.random() < 0.3  # careful thieves keep the amounts ordinary
        for i in range(rng.randint(1, 3)):
            factor = rng.uniform(0.8, 2.0) if quiet else rng.uniform(4, 60)
            rows.append(Payment(user, device, here, max(1, int(spend * factor)), when + i * 45, "account_takeover"))

    for user in testing:  # many tiny payments in seconds, to check that a stolen card works
        when = during(user)
        device, ip = f"bot-{user}", address()
        for i in range(rng.randint(4, 10)):
            rows.append(Payment(user, device, ip, rng.randint(1, 120), when + i * rng.randint(2, 15), "card_testing"))

    for ring in range(0, len(mules), 5):  # five accounts cashing out through one device
        device, when = f"mule-{ring}", START + rng.randint(15 * DAY, 45 * DAY)
        for i, user in enumerate(mules[ring : ring + 5]):
            _, _, spend = profiles[user]
            amount = max(1, int(spend * rng.uniform(1.5, 12)))
            rows.append(Payment(user, device, address(), amount, when + i * 600, "mule_ring"))

    rows.sort(key=lambda r: r.time)
    return rows
