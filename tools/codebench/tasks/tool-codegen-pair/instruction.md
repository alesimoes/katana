preciso da mesma funçao em dois arquivos, slug.py e slug.js (este com `module.exports = { slug }`): slug(texto, limite=40). minusculas, cada sequencia de caracteres
que nao sao letras a-z nem digitos vira um so `-`, sem `-` nas pontas, no maximo `limite` caracteres (e sem `-` no fim depois do corte). os dois tem que dar o
mesmo resultado pra qualquer texto. sem dependencias.
