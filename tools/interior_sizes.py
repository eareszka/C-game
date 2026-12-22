"""Furniture sizes for every interior, outline included, (wide, tall) in
pixels -- measured from Mother 1's rooms (art/reference/interiors_reference.png)
and set against the player, who stands PLAYER. Rooms take Mother 1's shape
and sizes; their colours and textures are this game's own."""
PLAYER = (14, 20)    # the player's sprite in a room
WINDOW = (16, 16)    # the back wall's windows: larger than Mother 1's (the user's), a tile
DOOR = (10, 24)      # the door in the side wall: wide along the wall, a head over the player
DOOR_FRONT = (14, 24)  # the same door seen square on, in a back wall (round rooms): 10 columns of a
                       # 45-degree wall are 14 across it -- the player's width -- and the same height
TALL = (26, 20)      # the dresser against the back wall: to the player's shoulder
BED = (32, 20)       # the sofa at the front left (31), to whole tiles
