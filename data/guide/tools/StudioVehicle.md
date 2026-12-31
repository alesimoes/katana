---
for: a car or pickup from one sentence, with doors, cabin, engine, lamps
ask: "carro preto com chamas no FiveM", "picape vermelha fosca com faixas brancas"
words: carro picape caminhonete sedan hatch viatura veiculo car pickup vehicle
group: cars
---
When: any car or pickup from words.
Not: a car that exists as a file is StudioFinish.
Not: a bus, truck, van, motorcycle or boat is not made here; StudioMake tries it as an object.
> StudioVehicle {"request": "carro preto com chamas", "fivem": true}
>> StudioVehicle {"request": "hatch vermelho com faixas brancas", "texture": 512, "lods": 1, "pictures": [], "out": "vehicles/red"}
- `request`: the words of the user; body, paint, drawing and wheels are read from them.
- `body`: only to correct: sedan, hatch, sport, pickup, wedge.
- `color`, `decal`: only to correct; decal is none, flames, stripes or two_tone.
- `fivem`: also the checked resource, installed when the server folder is configured.
More keys: pictures (front34, rear34, side, driver, dash, engine, trunk, open), texture, lods.
Back: vehicles/<name>/ with the .glb, copies, collision, pictures and `studio vehicle: ok`; with `fivem` the ensure line and the chat command.
Time: some minutes, almost all of it for the two pictures (several minutes each on a busy machine). The car itself takes less than a minute at 512 textures; pictures=[] leaves them out, and StudioRender shows it in seconds.
Answer: repeat every line `NOT DONE` to the user: it is a detail of the request that was not made.
Error: an unknown body or color is answered with the valid ones.
Limit: generic designs, no brands or plates. Not driven inside GTA V by anyone yet.
