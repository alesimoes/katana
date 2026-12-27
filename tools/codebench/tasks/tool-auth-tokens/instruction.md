tokens/ has six login tokens (JWT). Our service `orders` only accepts tokens signed with HS256 by the key in signing.key (the text of the file, without
the line break), from the issuer https://id.example.org, for the audience `orders`, and not expired. Write report.txt with one line per token, in
alphabetical order, as `file verdict`: for example `t9.jwt accepted`. The verdicts are accepted, bad-signature, unsigned, expired, wrong-audience and
wrong-issuer; each token has at most one problem.
