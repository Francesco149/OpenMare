# loan-default — grant loans to citizens until one fails to repay; what the lender does then

start: save:5631f3e42752

The end save of rd-grant-loan (Lübeck, Sep 1346, ~110k): one granted loan was repaid on its day (economy-records.md
"Granting a loan": a type-1 scheduler record, +16 lender = player, +17 borrower 0xff). The other outcome is untested:
game-guide.md §3 "Money lender" says defaulting borrowers can be impounded. Grant SEVERAL loans (every applicant
offered in Lübeck, and in the next town's lender if cheap — modest sums; the riskiest borrowers and the highest
interest, since a default is more likely there), then fast-forward (F12, resume after each popup) past their terms,
reading every letter about them. Stop at the first default (and follow what it offers: impound / wait / write off — read
each choice verbatim, take the one that keeps the record alive longest), or after ~8 game months with none (a valid
negative: then say what the repayment code decides — `python3 tools/ida/show.py` on the due-day handler, found from
the scheduler's type-1 dispatch).

steps:
- ticking == 1
forbid:
- money < 0

Name: the decision point (repaid vs defaulted: an RNG roll? the borrower class? the rate?), the default letter verbatim,
what changes in the scheduler record on default (a new due date, a flag, freed), impound (a building / goods taken? by
whom), money flows. Predicates "loans granted", "a loan defaulted" (or "all repaid"). Save IN GAME at the end,
`rd endsave`.
