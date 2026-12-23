# Politics and family

## The election that is always decided
quirk: 139

Every year the towns elect a mayor. When no merchant stands, four citizens compete, and the letter lists their votes, a little different each time. It looks like a real contest. It is not. The four have fixed weights of 80, 70, 65 and 59, and each gets a bonus between 0 and 31 that depends on the day. The strongest, however, does not draw: he always gets the full 31. That makes 111, and the second can reach 101 at best. The numbers move, the winner never does. The authors wanted lively results, but no surprises. The contest becomes open only when a merchant enters it.

## The councillor who was bought by someone else
quirk: 123

You sit down in the bath house and offer a councillor some gold. He is insulted: too little. Fair enough. But come back later and he does not sulk. He says he has just been talking to one of your competitors. Nobody bribed him. When a bribe fails, the game should note "belongs to nobody". It notes the number 1, and number 1 is a real trader on the list. That trader now owns the man without paying. It even works on a councillor you had already bought: offer him too little the second time, and you have given him away. Most likely "nobody" was once meant to be a different number, and one place was forgotten.

## How many children? Count the letters
quirk: 136

Married merchants can have children, and there is a limit. It has nothing to do with money, rank or the bride. The game counts the letters of your first name, divides by three, takes the remainder and adds two. A Tom may have two children, a Paul three, a Peter four, and a Konrad only two again. It is probably a shortcut. Families should not all be the same size, but nobody wanted to store one more number in the save game. The length of a name was at hand, it differs from merchant to merchant, and it never changes.

## Why your rivals stay single
quirk: 115

You get letters from the marriage broker; your computer rivals never marry. It was planned otherwise. The game contains a finished routine that finds them a partner with a random name, age and portrait, and schedules the wedding. It never runs. In front of it stands a question that should call a small function and look at its answer. The program looks at the function's address in memory instead, and that address always counts as "yes, skip this". The likely cause is a missing pair of brackets in the source code, which compilers of that time could accept.

## A feast at half price
quirk: 135

A celebration makes you popular, if there is enough to eat. The game looks into your office before the party: is there enough grain, meat, fish, beer, honey and wine for the guests? Then the guests sit down and eat twice that amount. During a famine they eat four times as much. If the barrels run dry, nothing happens. The verdict was given before the first bite, and the letter still praises a fantastic celebration. The check and the meal were probably written at different times, with a different idea of a portion. For the host it means that half of the food is enough.

## The thank-you letter that goes to a stranger
quirk: 116

A foreign town sends pirates after Hanseatic ships, and one of them attacks yours. The League should write to you: catch these pirates, there is a bonus for each. After four captured ships, 4,000 gold should follow. You will probably never see either letter. The game notes the number of the attacked **ship**, and in the next step reads the same number as the number of a **merchant**. The letters, the gold and the next pirates go to whoever has that number, or to nobody. Most likely one field of the record served two purposes, and nobody noticed that the second one never got its value.

## Your office was plundered. Did you own any carbines?
quirk: 116

During a boycott, an angry mob can empty your trading office in the boycotted town. There is a letter to tell you. The game goes through all 24 goods, takes each one, and notes whether there was enough of it to be worth a letter. But it keeps only one note and overwrites it for every good. What counts in the end is the last good on the list: carbines. Lose a full warehouse of wine and cloth, and you hear nothing. Lose a stack of carbines, and the letter arrives. The check was probably meant to remember any hit, not only the latest.

# Trade and the sea

## Skins wanted, fishermen delivered
quirk: 127

As Alderman you may found a new town. The game studies the whole Hanseatic League and picks the three goods it lacks most. Then it gives the new town the wrong ones. The League needs skins, and you get fishermen. It needs beer, and you get a workshop. It needs salt, and you get an iron smelter. The businesses stand in a numbered list, and the code that writes down the wish starts counting one place away from the code that reads it. So every wish slips to the next line. The place for the town, however, is chosen for the goods that were really missing.

## Computer traders sometimes shop for free
quirk: 80

When a town has less than one barrel or load of something left, its price function answers 0, meaning "not for sale". For you that is harmless: an order below one barrel is rounded to nothing. A computer trader does things in another order. His ship first takes the goods out of the store and then asks what they cost. If he has just emptied the store, the answer is 0, and the whole cargo is free. In all other cases he pays only five sixths of the price. The discount looks like deliberate help for the computer. The free cargo looks like an oversight, because one value has two meanings.

## A convoy is judged before the goods are gone
quirk: 88

Buy up goods that a town needs and your reputation there drops. How much depends on how little is left. With a single ship, or through your office, the game takes the goods first and then looks at the store. With a convoy it looks first and takes the goods afterwards. If the store was still well filled, the first ship of a convoy can empty it without any damage to your name, while a single ship doing the same is punished. The convoy has its own copy of the buying code, and in that copy two steps are swapped. Probably nobody noticed, because the change in reputation is small.

## The sea map that does not know about winter
quirk: 122

In a hard winter a port can freeze shut. The sea map has code for that: it should refuse to send ships there, and play three extra animations on the water. Neither ever happens. The code looks for the "frozen" mark in the wrong table, in a number too small to contain it. It is like asking for the 27th letter of a 16-letter word. So the map accepts your order, the ship sails all the way, and only there does the ice stop it, because that part of the game looks in the right place. Perhaps the mark once lived in the other table and was moved.

## The storms the designers drew are not in the game
quirk: 75

You would expect winter storms to rage where the designers put them. They wrote a table of six, two of them in the far east of the map, each with its own chance and dates. The game reads only the first one correctly. After each storm it should move on by one whole entry, seven numbers. It moves on by one number instead. So a day of the year is read as a probability, and a spread as a position. One of these accidental storms has a 32 % chance at every attempt, ten times that of the real one. It is a classic slip in C: the step was counted in numbers, not in table entries.

## Storms want to hold your ships, but ships are too fast
quirk: 77

Sail into a summer storm and your hull suffers, but you hardly lose time. That was not the plan. Every eighth step the game tries to undo the movement of a ship in a storm, piece by piece, as long as the ship stays on the same point of the map grid. But most ships cover about a whole point in a single step. The very first piece would already move the ship to another point, so the game stops and undoes nothing. Only slow, heavily loaded or battered ships lose a few percent of their way. The storms themselves never move at all: they stay in one place for 10 to 15 days.

## The grudge list nobody reads
quirk: 67

When a sea battle ends and both convoys survive, the game writes down who fought whom: each ship of one side against each ship of the other. The note lasts for one day. It is counted down on every tick and even stored in your saved games. But no part of the game ever reads it. Most likely it was meant to keep two fleets from attacking each other again the moment a battle ends, and the rule that should have used the list was never written, or was taken out again. The bookkeeping stayed.

# Time and numbers

## Do not fast-forward after a victory
quirk: 118

You have beaten back a siege, and the enemy is marching off. You press F12 to skip a few weeks, and press it again in the same town: the game can crash. After a siege its record is kept for 18 to 38 days, then deleted. During fast forward the days pass, but the figures in the town stand still. When time returns to normal, the retreating soldiers want to look something up in a siege that no longer exists. Other parts of the same routine check for that case; this one was forgotten. To be safe, let the soldiers leave first.

## Reading the news can kill you, but only much later
quirk: 154

"Beneke has struck again", says the window, and you leave it open while you get a coffee. Meanwhile more things happen, and the game puts them in a queue behind the window. For every newcomer it makes the queue one place longer: it copies all waiting texts to a bigger list and throws the old list away, and with it, by mistake, the texts themselves. The new list now points at paper that is already in the bin. Each further event throws the same texts away once more, and each time a counter that no longer belongs to them goes down by one. That counter has become a signpost for the memory of the whole game. Nothing happens for minutes. Then the game wants to save, follows the signpost, and falls into a hole. We met it in a test that played three years in a quarter of an hour, and it took a second program to watch every single text to find it. Among the crashes "after a long session" that players have reported for twenty years, some are probably this one.

## Pause is just very, very slow
quirk: 58

Press Pause and the game seems to stand still. It does not. The five normal speeds take between 120 and 20 seconds for a day. Pause is handled as one more speed, at 15 minutes a day. Go and make dinner, and the date will have moved on when you come back. The programmers probably took the shortest way: a speed setting already existed, so Pause became a number in it, and nobody needed a second rule that stops the clock.

## The world starts without you
quirk: 60

Start a new game in 1345 and the calendar says 12 July. Why July? The game creates the world on 1 March and then lets it run before you see it: ten weeks, plus one more week for every five years after 1300. For 1345 that makes 19 weeks in which the towns eat and produce and your rivals trade. So the warehouses you find are the result of a real, simulated spring. Choose 1300 and you begin on 10 May; choose 1400 and it is already 27 September.

## The gold counter that loves the number seven
quirk: 49

When you earn money, the figure at the top does not jump; it rolls like an odometer. Look closely and it moves in odd steps: 10,007, then 1,007, then 107, 17 and finally 8. The rule is a power of ten that fits the distance, plus seven. With round steps the last digits would stand still while the front ones move. The extra seven keeps every digit turning. Going from 0 to 30,000 takes 24 steps, about a second and a half, and the coin next to it spins for exactly that long.

