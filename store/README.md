# Putting Guns & Monsters on Google Play

Everything to upload is here or in `build/`. Do the steps in this order.

| What | Where |
|---|---|
| The game (App Bundle) | `build/guns-and-monsters-<number>.aab`, made by `tools/build-aab.sh` |
| Texts | [listing.md](listing.md) |
| Icon, banner | `icon.png`, `banner_giant.png` (or `banner.png`, with the logo) |
| Screenshots | `screenshots/` (both) |
| Privacy policy | `privacy-policy.html` |

## Before you start
1. **Back up `~/.android-keys/guns-and-monsters`** (key + password) to a USB stick or a private cloud folder. Every update has to be signed with it. Never send it to anyone.
2. Pick an email address for players. Everybody can see it, so a new one just for the game is best.
3. Write that address into `privacy-policy.html` in place of `PUT-YOUR-CONTACT-EMAIL-HERE`, and put the page online (Google Sites is free: new site, paste the text, Publish). Keep the link.

## 1. The account
1. https://play.google.com/console : create a **personal** developer account, developer name `simpleGames99`, pay 25 dollars once. You must be 18 or older; if you are not, a parent has to own the account.
2. Google checks your ID, phone number and that you have an Android phone. This can take some days.
3. Set up a **payments profile** (Google needs it to pay you) and join the **15 % service fee** programme. Because the game sells something, Google may show your name and address on the game's page. Read what it says there before you agree.

## 2. Make the app
Create app: name `Guns & Monsters`, language English, **Game**, **Free**. (A free game can never be changed to a paid one; selling things inside it is fine.)

## 3. "App content" answers
| Question | Answer |
|---|---|
| Privacy policy | your link |
| Ads | No, it has no ads |
| Sign-in details (was "App access") | **Yes**, parts are restricted (there is something to pay for). Name `Review code`, no username or password. "Any other information": the text below, with the code from `~/.android-keys/guns-and-monsters/review-code.txt`. Tick the box that it gives full access. |
| Target audience | 13-15, 16-17, 18+. Do **not** tick younger ages |
| Data safety | Since the version with INTERNET multiplayer: collects or shares user data: **Yes**. Encrypted on the way: **Yes**. Accounts: none. Data type: only **Device or other IDs** (the random id Epic Online Services gives the phone): collected, **optional** (only for players who choose internet multiplayer), purpose **App functionality**. (Versions without it: **No**.) Put the new `privacy-policy.html` on your page first |
| Advertising ID | No |
| News, health, financial, government app | No |

Text for the sign-in details (max 500 characters; needs a bundle that has the REVIEW CODE button). Keep the code secret, it opens the paid parts for free:

    No login. To unlock all paid content for free: main menu > PRIVACY > REVIEW CODE, type <CODE>, press OK, then BACK. EXTRAS in the main menu (Labyrinth, Castle Defence, Survival, Multiplayer) is then open; the Lake missions are free for everybody. In a game, the pause button (top left) > CODES takes codes: skipDay10 jumps 10 missions ahead, invincibility10 makes you invincible for 10 minutes. Multiplayer needs two phones (internet or same Wi-Fi).

**Content rating** (category Game). Answer what is true:
- Violence: **yes**, the player shoots monsters with guns, in first person. The monsters are fantasy creatures; some of the player's allies look human and can be hurt too.
- Blood: **yes**, red splashes when something is hit. No torn-off body parts.
- Scary things: mild (monsters, a crocodile that jumps out).
- Nudity, sex, bad language, drugs, gambling: **no**. (The allies are men in shorts without a shirt.)
- Players talk to each other or share things: **no** chat, voice, names or pictures. Users interact: **no** (Lithuanian "Ne", seen in the form on 2 Jan 2027: it asks only about talking, texting or sharing pictures and sound). Online play itself exists: a game can be hosted for anyone (strangers can play together, without being able to say anything to each other) or privately with a 6-digit code.
- Digital purchases: **yes**. Random items (loot boxes): **no**.

## 4. Upload and the purchase
1. Testing > Closed testing > make a track, upload the `.aab`. Say yes to Play App Signing.
2. Monetize > Products > **One-time products** > create: product ID **`full_game`** (exactly this, it can't be changed later), name `Full game`, description `Opens EXTRAS for good: Labyrinth, Castle Defence, Survival and Multiplayer.`, base price 1.00 EUR (Google turns it into each country's own price, so never write a price in any text). Activate it.
3. **Settings > License testing**: add your own Google address **and those of all your testers**. They beat mission 4 (EXTRAS isn't in the main menu before that), press EXTRAS there, then UNLOCK EXTRAS, and choose "Test card, always approves": it opens at once and nobody pays. (Without this, testers would have to pay like everybody else.)
4. Install the game **from the Play link** and check: EXTRAS appears in the main menu once mission 4 is beaten and shows the lock screen with a price and the 21-day countdown, buying opens it, and it stays open after installing the game again. Buying can't work in a copy installed over USB.

## 5. The 12 testers
New personal accounts need 12 people who join the closed test and stay in it for **14 days in a row**. Get about 20, some always leave. After that, press "Apply for production".

Text to send them:

    Hi! I made an Android game, Guns & Monsters, and Google needs 12 testers before I can publish it.
    It is free. Please: 1) open this link and press "Become a tester": <LINK>
    2) install the game from Google Play, 3) play a little and keep it installed for at least 14 days.
    EXTRAS appears in the main menu once you beat mission 4. It opens by itself 21 days later, or at once if you pay. Press EXTRAS, then UNLOCK EXTRAS, and choose the TEST CARD that
    "always approves": it costs nothing. If you see your own real card there instead, don't buy, write to me.
    Tell me what was bad or broken. Thank you!

## 6. "Apply for production": what the testers said and what was changed
After the 14 days Google asks how the closed test went. A testing service (Testers Community) tested the game and wrote a report: no crashes or bugs on any device. What it suggested, and what was done:

| Suggested | Done? |
|---|---|
| Tutorial for new users | **Yes** (1 Jan 2027): 22 steps, offered at the first NEW GAME and always under INFO in the main menu |
| "Rate your app" button | **Yes** (1 Jan 2027): SETTINGS > RATE ON GOOGLE PLAY; also asked after Lake missions 8 and 12 and Castle Defence days 6 and 9, with REMIND ME LATER / I ALREADY RATED IT / DON'T REMIND ME AGAIN |
| "Share app" button | No |
| Ask before the Back button closes the game | No |
| Longer store description with more keywords | Look at listing.md before answering |
| Achievements, leaderboards, a way to report problems | No |

The service also sent ready-made answers. Don't paste them as they are: they say a share button, an exit question and a new description were added. Write only what is in the version you send. Answers that are true now:

**What feedback did you get, and how?**

    The testers sent a written report after playing on different devices and Android versions. They found no crashes or bugs. They asked for a tutorial for new players and a button to rate the game, and also suggested a share button, a question before the Back button closes the game, and a longer store description.

**What did you change because of the test?**

    I added a hands-on tutorial: it is offered when somebody starts the game for the first time, and lets them try every button, shooting at targets and the shop, one step at a time. I also added a button in the settings that opens the game's Google Play page to rate it, and a reminder after some missions that can be turned off for good.

**How did you decide the game is ready?**

    The testers found no crashes or bugs, and I added the two things I found most useful from their report: the tutorial and the rate button.

(How you found your testers: say that a paid testing service was used. Add friends or other players only if there were any.)

The test goes on while you wait, and testers get every update, so new things (multiplayer too) can still be tested. They won't find multiplayer by themselves: it is EXTRAS > MULTIPLAYER, locked until mission 4 is beaten and then 21 more days, or the test card purchase. Tell them how to get there, and that two phones are needed.

## Every update (testers get it by themselves)
1. Commit, then `tools/build-aab.sh` (the number goes up by itself) and `tools/check-aab.sh`.
2. Play Console > Testing > Closed testing > **Alpha** > Create new release: upload the new `.aab`, paste "What's new" from [listing.md](listing.md), Next, Save.
3. Publishing overview > send for review. Testers' phones update once Google has approved it (or they press Update in Google Play).

Same track, same testers, same join link; the 14 days go on. Purchases and saved games stay. A number can be uploaded only once.
When something in the game is renamed or a paid part changes, also check: the store page's texts and pictures, the `full_game` description, the sign-in details text (section 3), the trailer.

## New pictures and trailer
    KEEP=1 tools/trailer.sh; KEEP=1 FRAMES=14 tools/trailer.sh banner_mg banner_wide     (the game plays its scenes by itself)
    SHOTS_MAP="/Game/Maps/Lake?Castle" SHOTS_W=1920 SHOTS_H=1080 tools/shots.sh -storebuild -shots=75     (for banner.png and the fire breather)
    tools/art/store_graphics.py        (from Saved/StoreFrames: screenshots/, banner.png, banner_giant.png)
    tools/trailer.sh all     (the trailer's scenes with touch buttons)
    tools/art/gen_music.py DIR S_Music_Lake && tools/art/trailer.py DIR/S_Music_Lake.wav
