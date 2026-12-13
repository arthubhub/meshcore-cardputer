# README gallery (fr): the main screens, each in another theme. make -C app/sim readme-images copies the shots to
# docs/images/, then python3 tools/readme_gallery.py frames them.
lang fr
name Raphael
time 1793541600
pos 43.6116 1.3346
battery 82
themes ../../docs/themes
tiles build/maptiles
gps fix 9
contact Colomiers 0 repeater pos 43.6108 1.3409 key a1
contact Blagnac 1 repeater pos 43.6378 1.3906 key be
contact Toulouse 1 repeater pos 43.6047 1.4442 key db
contact Bob 3 fav pos 43.6420 1.4800
contact Alice 2 pos 43.6000 1.3700
nearby Colomiers -4.5 -6.2
nearby Pibrac -9.0 -11.5
rxroute - Bob taken 1 db,be,a1 Salut ! Tu es dans le coin ce soir ?
wait 1000
rxch Public Lea Rando samedi, ça dit à qui ?
rxch Public Alice Quel coucher de soleil !
rxch Public Zoe +1 @[Alice]
rxch Public Marc <3 @[Alice]
rxch Public Lea +1 @[Alice]
wait 1500
hear Colomiers 7.2
hear Bob 6.5
wait 1500

# The same home screen in every theme: the built-in ones, then the two files of docs/themes
wait 5000
theme Light
wait 100
shot readme_fr_t1_light
theme High contrast
wait 100
shot readme_fr_t2_highcontrast
theme Amber
wait 100
shot readme_fr_t3_amber
theme Dark
wait 100
shot readme_fr_t4_dark
theme Night
wait 100
shot readme_fr_t5_night
theme Forest
wait 100
shot readme_fr_t6_forest
theme Ocean
wait 100
shot readme_fr_t7_ocean

# Home, Dark (the default)
theme Dark
key `
wait 3000
shot readme_fr_g1_home_dark

# A channel: reactions under a message, a meeting point - Light
theme Light
key m
key enter
type /meet pont
key enter
wait 3000
shot readme_fr_g2_chat_light
key fn+`
key fn+`

# Live packet tracer (map and graph), Ocean: a theme file from the microSD card
theme Ocean
pkt ADV Bob 2 6.0
pkt ADV Alice 1 5.0
pkt TXT Zoe 1 4.0
pkt ADV Marc 3 3.0
pkt ADV Lea 1 5.0
pkt ADV Lea 1 5.0
pkt ADV Lea 1 5.0
pkt ADV Lea 1 5.0
pkt ADV Lea 1 5.0
pkt ADV Lea 1 5.0
pkt ADV Lea 1 5.0
pkt ADV Lea 1 5.0
wait 300
key t
key v
wait 3500
shot readme_fr_g3_flow_ocean
key `

# Compass towards Bob, Amber
theme Amber
key g
key b
wait 1200
shot readme_fr_g4_compass_amber
key `
key `

# The route of Bob's message, on the offline map - High contrast
theme High contrast
key m
key .
key enter
key fn+;
key enter
key t
key t
wait 300
shot readme_fr_g5_route_contrast
key `
key `
key `
key fn+`
key fn+`

# Repeaters in direct radio range, Night: red only, keeps your night vision
theme Night
key n
wait 2500
shot readme_fr_g6_nearby_night
key `

# Settings, Forest (theme file)
theme Forest
key s
key .*11
shot readme_fr_g7_settings_forest
key `

# First start: from the GPS position to the radio preset and the time (Dark), then the tour of the keys (Light)
theme Dark
firstboot
key .
key enter
pos 38.7223 -9.1393
gps fix 9
wait 1100
key enter
shot readme_fr_g8_setup_dark
key enter
key enter
theme Light
key enter
key enter
wait 300
shot readme_fr_g9_tour_light
