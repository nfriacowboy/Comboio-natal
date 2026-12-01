## What and why
Closes #

## How it was tested
- [ ] New/changed behaviour is covered by tests; `devsecops check . ci` passes

## DevSecOps checklist
- [ ] Branch follows gitflow and targets the right base (`develop`; `main` only for release/hotfix)
- [ ] `devsecops scan .` clean (secrets, SAST, dependencies)
- [ ] `devsecops sonar-scan .` quality gate passed; new hotspots reviewed
- [ ] No secrets, credentials or personal data in code, logs or fixtures
- [ ] Input validation / authorisation reviewed for new endpoints or data flows
- [ ] Docs, CHANGELOG (Unreleased) and runbooks updated where behaviour changed
- [ ] Security-relevant change labelled `security:review-required`
