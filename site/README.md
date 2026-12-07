# katana website

Static site for katana (a home page and an architecture page), served by Firebase Hosting (hosting is the right product here:
the page is static, so no Firestore database is needed).

- `public/index.html`: the home page (inline CSS, a few lines of inline JavaScript for the copy buttons, no external requests).
- `public/architecture.html`: the architecture page (`/architecture`, `cleanUrls`): the layer diagram as inline SVG (a wide and a narrow layout, switched by CSS, light and dark through `prefers-color-scheme`), the layers with the status of each component, the glossary. Same rules as the home page. Its text comes from `docs/architecture.md`; the diagram is also saved as `docs/img/architecture.svg`. When the status of a component changes, change `docs/architecture.md` first and then this page and the SVG.
- `firebase.json`: Hosting configuration (public folder, cache and security headers).

## Preview locally

```
cd site/public && python3 -m http.server 8090      # http://127.0.0.1:8090
```

The local server has no `cleanUrls`: open `/architecture.html`; on Firebase it is `/architecture`, and the nav link on the home page uses that form.

## Publish (needs your Firebase account, done by the owner)

```
npm install -g firebase-tools        # or use: npx firebase-tools <command>
firebase login
cd site
firebase use --add                   # pick or create the Firebase project; writes .firebaserc
firebase deploy --only hosting
```

Publishing puts the page on a public URL (`<project>.web.app`).
Keep the text in `index.html` and `architecture.html` in sync with the repository `README.md` when the project changes.
