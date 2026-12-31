---
for: any garment, armor, footwear or hat, put on a person
ask: "tunica medieval marrom com capuz", "armadura de placas no heroi", "bone preto e tenis branco"
words: armadura roupa tunica vestido camisa camiseta calca jaqueta casaco capuz bone chapeu tenis bota sapato uniforme terno armor armour clothes outfit dress shirt jacket hat boots shoes tunic
acts: vista|veste|vestir|wear|dress+personagem|homem|mulher|pessoa|ele|ela|him|her|glb
group: people
---
When: clothes for a person: one piece, several, or a whole set (peasant, noble, knight, monk, wizard, viking, pirate).
Not: the person itself is StudioCharacter.
Not: an object that is not worn is StudioMake.
> StudioWear {"request": "tunica medieval de la marrom com capuz", "person": "homem de 40 anos forte", "out": "people/hero"}
> StudioWear {"request": "armadura de placas", "on": "people/hero/hero.glb", "out": "people/knight"}
- `request`: the clothes in words, Portuguese or English; or a saved .glb to cut again for another body.
- `on`: a person already made; `person`: instead of `on`, who wears it, in words.
- `request` also puts things in the hands or on the body: "elmo debaixo do braço", "espada na cintura", "escudo nas costas".
- `only`: replaces the clothes instead of adding to them.
- `save`: keeps the piece in a file. `fivem`: also makes the clothing resource.
Back: the dressed person as .glb with skeleton, and pictures.
Answer: repeat to the user every line `NOT DONE`: it is a detail that was not made.
Time: minutes; more for many pieces.
Error: it says which word it did not know and what it used instead; tell the user.
Limit: clothes follow the bones; capes and skirts do not swing. Plates open gaps at a bent knee or a raised arm. Suits have no lapel or pocket, and footwear is three shapes dyed. For FiveM the pieces are heavier than advised. Nothing was tried in a game.
