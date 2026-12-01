# Security policy

## Reporting a vulnerability
Do not open a public issue. Use GitHub's private vulnerability reporting (Security > Report a vulnerability) or
contact the maintainers privately. We answer within 5 working days and agree a disclosure date with you.

## How this project is protected
- Secrets never enter the repository: gitleaks runs before every commit and in CI.
- Every push runs the test suite, SAST (semgrep), dependency/CVE scanning (trivy) and, locally, SonarQube with a
  quality gate.
- `main` and `develop` only change through reviewed pull requests with green CI.
- Security findings are tracked as issues labelled `type:security`, fixed with a regression test.
