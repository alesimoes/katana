---
title: A car, from the sentence to FiveM or an engine
for: a car or pickup, from words or from a file
ask: "quero um carro preto com chamas no FiveM", "faz uma picape vermelha", viatura, veículo
needs: StudioVehicle
---
1. From words, one call:
> StudioVehicle {"request": "carro preto com chamas", "fivem": true}
2. Look at the pictures. To correct, repeat the request with the key that was wrong.
> StudioVehicle {"request": "carro preto com chamas", "body": "sport", "fivem": true}
3. A car the user already has as a file:
> StudioFinish {"file": "art/truck.glb", "class": "truck", "out": "parts", "fivem": true}
4. For Godot or Unreal send the .glb with kind vehicle: the wheels turn and it can be driven.
> StudioExport {"engine": "godot", "project": "godot-game", "file": "vehicles/sedan_black_flames/sedan_black_flames.glb", "kind": "vehicle"}
5. Give the user the folder, the `ensure` line and the chat command. Brands and real models are not made: say so if asked.
