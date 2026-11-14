# grant-loan — lend money to a citizen at the money lender and collect it back

start: save:f32525402ae8

The end save of rd-contract: Rostock, 11 Sep 1346, ~108k, a Trader with a route ship. rd-loan took a loan (the
lender's `lub_offers`, the loan pool `loan_pool` in vars.json; economy-records.md "Loans, businesses"). The other
side is untested (game-guide.md §3 "Money lender": Grant loan — up to 3 applicants, you set the interest; Granted
loans; defaulting borrowers can be impounded). Sail / go to Lübeck's lender (DRIVER.md "Money lender"), open Grant
loan, read every applicant verbatim (amount, term, interest asked), grant one (a modest amount), then fast-forward
past its term and see the repayment (or the default).

steps:
- ticking == 1
forbid:
- money < 0

Name: where a granted loan lives (the same pool as a taken loan? a direction flag — `rd ram mark` / `diff` around
the grant), its fields (amount, rate, term, debtor), the weekly interest / the repayment booking (money, letters
verbatim), a default if it happens. Predicates "loan granted", "loan repaid". Save IN GAME at the end, `rd endsave`.
