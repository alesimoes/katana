what: PAID external service that makes a 3D model from a text or an image
first: tell the user what will be sent out and that it costs credits; load the skill tripo-model
order: text_to_model or image_to_model, then task(id) until the file is saved
people: a photo of a person is never sent; `katana studio import style` takes only its style and gives a text for text_to_model
then: `katana studio import person|vehicle <file.glb> -o <folder>` puts it in a game
avoid: again=true, private pictures, and anything Blender can do for free (scaling, converting, simple shapes)
