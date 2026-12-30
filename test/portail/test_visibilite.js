const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');

const source = fs.readFileSync('RadioReveil/src/Portail.cpp', 'utf8');
const bloc = source.match(/page \+= F\("'>const champ=[\s\S]*?<\/script>"\);/);
assert.ok(bloc, 'Script de visibilité absent');
const script = [...bloc[0].matchAll(/"(?:[^"\\]|\\.)*"/g)]
  .map(element => JSON.parse(element[0])).join('')
  .replace(/^'>/, '').replace(/<\/script>$/, '');

let clic;
const champ = { type: 'password' };
const bouton = {
  hidden: true,
  attributs: {},
  setAttribute(nom, valeur) { this.attributs[nom] = valeur; },
  addEventListener(type, fonction) {
    assert.equal(type, 'click');
    clic = fonction;
  }
};
const document = {
  getElementById(id) {
    if (id === 'jeton-ha') return champ;
    if (id === 'visibilite-jeton') return bouton;
    throw new Error(`Élément inattendu : ${id}`);
  }
};
vm.runInNewContext(script, { document });
assert.equal(bouton.hidden, false);
assert.equal(champ.type, 'password');
clic();
assert.equal(champ.type, 'text');
assert.equal(bouton.attributs['aria-pressed'], 'true');
assert.equal(bouton.attributs['aria-label'], 'Masquer le jeton');
clic();
assert.equal(champ.type, 'password');
assert.equal(bouton.attributs['aria-pressed'], 'false');
assert.equal(bouton.attributs['aria-label'], 'Afficher le jeton');
console.log('Visibilité du jeton : test réussi.');
