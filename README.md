# Under Rubble

Dig and build in a world under the ground.

![Under Rubble](screenshot.webp)

The first steps of a game, with materials to dig, build with and make tools from.

## Put it on your site

Unzip the [latest release](https://github.com/dbulk/under-rubble/releases/latest) into a folder on your site, load its script, and put the game where you want it:

```html
<script type="module" src="/under-rubble/under-rubble.js"></script>
<under-rubble style="height: 700px"></under-rubble>
```

It fills the box it's given, so give it a height. The `index.html` in the folder plays it on a page of its own. `icon.svg` and `apple-touch-icon.png` are the game's icons, for your pages to use. The world is kept in IndexedDB, in a database called `under-rubble`, under the key `world` in its `saves` store. A saved world that can't be used is copied to a key starting with `refused-` before a new one is written over it, and these copies are never removed. One that can't even be read is left as it is, and nothing is saved until it can be.

Also stored is the sound setting, in `localStorage`, under a key starting with `under-rubble:`.

### Sound

By itself the game has its own sound button. Set `effects-volume`, from 0 to 1, and it uses that and hides its button. The element's `channels` property lists the sounds it has, `['effects']` here.

```js
document.querySelector('under-rubble').setAttribute('effects-volume', '0.5');
```

## Development

`npm install`, then `npm start` to play it, `npm test` and `npm run lint` to check it, and `npm run build` to write it to `dist/`. Pushing a version tag publishes a release.

## License

[MIT](LICENSE)
