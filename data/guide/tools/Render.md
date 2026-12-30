---
for: an image from words, or changing a picture: concept art, texture, poster
ask: "desenha uma capa para o jogo", "tira o carro dessa foto"
words: imagem desenho ilustracao poster logotipo image drawing illustration picture
acts: desenha|desenhe|draw
alone: yes
group: look
---
When: the user wants a flat picture, not a 3D model.
Not: a picture of a model that exists is StudioRender.
Not: before StudioMake; it draws its own picture.
> Render {"brief": "a stone castle at sunset, wide view, warm light", "engine": "stable", "size": "1024x576", "out": "castle.png"}
> Render {"from": "last", "brief": "the same castle at night, torches lit"}
- `brief`: the whole prompt in English; plain color names.
- `engine`: stable (fast preview, default) or flux (final quality): show the preview and ask first.
- `from`: last, a number or a file: starts from that picture.
- `region`, `mask`, `expand`: change only a part, or widen it.
Back: the .png and which engine ran.
Time: from half a minute to many minutes, on the graphics card.
Error: a brief over the limit is refused: write it shorter. A missing model file is said: tell the user.
Limit: the picture is not 3D, and text inside it comes out wrong.
