# Roadmap

v0.2 is a local, single-user prototype. These are the steps that would matter most next, roughly in order.

1. **OAuth instead of app passwords.** Read-only, header-only scopes (Gmail API `gmail.metadata`, Microsoft Graph
   `Mail.ReadBasic`) instead of a password that grants full mailbox access. Also reaches All Mail, not only the inbox.
2. **Verified end-to-end integrations.** Test real OTP delivery over SMTP and the live HIBP API with a real key
   (both are unverified in v0.2, see [security.md](security.md)).
3. **Android companion app.** Read SMS on the phone itself, mask them there, and send only sanitised evidence, so no
   SMS backup file is needed.
4. **Engine-exported signal vocabulary.** Let the engine publish the exact signal words it uses, so the browser and
   server can discard every other word of a subject before upload (stricter text minimisation than today's masking).
5. **Larger, community-maintained catalog.** More services with **verified** sending domains and verified,
   identifier-specific instructions (`how_email` / `how_phone`), reviewed like code. Unverified entries stay out;
   generic guidance covers the rest.
6. **Public Suffix List.** Replace the small built-in list of multi-part suffixes with the official list, so more
   breach records can be merged safely (today uncertain domains stay separate).
7. **AI-assisted explanations (opt-in).** Plain-language explanations generated from sanitised metadata only (service
   names, categories, factor values, levels); never addresses, subjects, codes or unknown sender names. The engine
   keeps every decision. Not implemented in v0.2.
8. **Validation of the risk weights.** Compare the heuristic scores with real account-takeover cases and expert
   ratings; publish the method and adjust the weights through `config/risk_weights.json`.
9. **Multi-user deployment.** HTTPS, persistent encrypted storage only with consent, accounts, audit logging and a
   threat model for a hosted service.
