# Enemy Nations: research reference (Revival 3.00.016)

Generated from the shipped game data of the 3.00.016 release (`data/research/research.rif`, `data/units/units.rif`, `data/language/9/9.rif`; sources in `enations_latest/data/`) and, for the extra Revival topics, from the in-code setup in `enations_latest/src/research.cpp`.

![Research tree](docs/tech-tree.png)

(Vector version: [docs/tech-tree.svg](docs/tech-tree.svg))

**How it works:** research runs in the Research Institute. A topic only shows up in the list once its *prerequisite topics* are discovered and its *required buildings* exist. "Unlocks" = buildings and vehicles that cannot be built without this topic (they may need other topics too). Topics without unlocks give an upgrade instead; the "After discovery" text says what.

In the tutorial (Training Grounds) a topic also only appears from a certain mission on ("Tutorial mission").

## Original topics

Balloons, Gliders, Prop Planes, Jet Planes and Rockets are free and already "discovered": they are the story of why there are no aircraft on this planet. Rockets also count as a prerequisite for the Rocket Launcher.

### Sailboats

- **Cost:** 48k research points
- **Needs buildings:** Vehicle Factory
- **Unlocks:** Seaport, Marines (vehicle)
- **Tutorial mission:** from 8

> While the wind and waves would make it tricky we think we can develop a sailboat

**After discovery:** The air currents are too unpredictable. Every boat ended up getting blown every which direction until it was thrown against some rocks. However, with a motor we can avoid that problem.

### Motorboats

- **Cost:** 58k research points
- **Needs topics:** Sailboats
- **Unlocks:** Cargo Ship (vehicle), Gunboat (vehicle), Destroyer (vehicle), Frigate (vehicle), Landing Craft (vehicle)
- **Tutorial mission:** from 9

> We should be able to develop a marine motor to put on our best sailboat design.

**After discovery:** We have conquered the seas. Now we can travel to the four corners of the globe. Build a shipyard and we will build naval vessels.

### Cargo Handling

- **Cost:** 68k research points
- **Unlocks:** Cargo Ship (vehicle)
- **Revival bonus:** trucks carry +10% cargo; also opens the Servo-Loaders line (up to +40% total)
- **Tutorial mission:** from 9

> We should be able to design and build cranes, forklifts, and the other equipment we need to move heavy cargo around.

**After discovery:** We now have the ability to handle cargo for large trucks and even freighters.

### Fire Control

- **Cost:** 58k research points
- **Unlocks:** Command Center, Pillbox, Bunker, Fort, Mortar (vehicle), Cannon (vehicle), Rocket Launcher (vehicle), Destroyer (vehicle)
- **Tutorial mission:** from 3

> All of our weapons are being controlled and sighted by eye. We should be able to design somewhat sophisticated fire control systems using the materials we have here.

**After discovery:** We now have basic fire control for our weapons. We can use this in our more advanced vehicles and as the basis for research into more advanced radar and sighting systems.

### Landing Craft

- **Cost:** 68k research points
- **Needs topics:** Motorboats, Fire Control, Large Vehicles
- **Unlocks:** Landing Craft (vehicle)
- **Tutorial mission:** from 10

> With what we have learned in building naval vesels for the seas here we should be able to design a landing craft where the ramp will withstand the seas.

**After discovery:** We have a successful design for a front ramp for landing craft. Our shipyards can now build landing craft and we can use them for amphibious assaults.

### Naval Construction

- **Cost:** 148k research points
- **Needs topics:** Motorboats, Fire Control, Heavy Vehicles, Artillery
- **Needs buildings:** Weapons Factory, Smelter
- **Unlocks:** Frigate (vehicle)
- **Tutorial mission:** from 11

> We should be able to design a ship that is larger than any we have yet created.

**After discovery:** We can now build large ship hulls. With this we can build Frigates and rule the seas. We have also learned some useful tricks for our radar research.

### Large Vehicles

- **Cost:** 58k research points
- **Needs buildings:** Smelter, Vehicle Factory
- **Unlocks:** Bunker, Repair Facility, Heavy Rover (vehicle), Infantry Carrier (vehicle), Boss8800 (vehicle), Cannon (vehicle)
- **Tutorial mission:** from 5

> With the materials we have discovered and the steel we are creating we should be able to develop larger vehicles than the small ones we are presently building.

**After discovery:** We learned a lot working on this. Not only can we now build larger vehicles, but we should be able to build ones that are more accurate, effective, and more effectively armored.

### Heavy Vehicles

- **Cost:** 98k research points
- **Needs topics:** Large Vehicles
- **Needs buildings:** Assault Factory
- **Unlocks:** Fort, Atomizer (vehicle), Rocket Launcher (vehicle)
- **Tutorial mission:** from 6

> We should be able to adapt engines and frames to build very heavy vehicles.

**After discovery:** We should now be able to build the heaviest vehicles you desire. We also learned how to build even bigger fixed gun emplacements as well as some useful information on extending the range and improving the accuracy of our units.

### Armored Vehicles

- **Cost:** 48k research points
- **Unlocks:** Dread Factory, Weapons Factory, Repair Facility, Heavy Rover (vehicle), Infantry Carrier (vehicle), Destructor (vehicle), Boss8800 (vehicle), Atomizer (vehicle), Destroyer (vehicle), Frigate (vehicle), Landing Craft (vehicle)
- **Tutorial mission:** from 4

> We should be able to develop an effective armor using the steel we are producing and the composites we are developing with local minerals.

**After discovery:** We have come up with an armor that is surprisingly effective. Some of the local minerals do wonderful things when mixed with steel. We can now produce armored units.

### Artillery

- **Cost:** 48k research points
- **Needs topics:** Fire Control
- **Unlocks:** Dread Factory, Assault Factory, Repair Facility, Mortar (vehicle), Cannon (vehicle), Rocket Launcher (vehicle), Frigate (vehicle)
- **Tutorial mission:** from 5

> With everything else we have learned it should be easy for us to create all the pieces we need to build artillery. After all, it's not that different from a tank gun.

**After discovery:** Well, it wasn't easy but we did it. We can now build units capable of indirect fire. And solving all the unexpected problems we hit helped us learn more about making better weapons.

### Tanks

- **Cost:** 48k research points
- **Needs topics:** Armored Vehicles
- **Unlocks:** Destructor (vehicle), Boss8800 (vehicle), Atomizer (vehicle)
- **Tutorial mission:** from 4

> If we can develop hi-strength ball bearings and lighter armor we can build tanks. Swiveling turrets are a very effective weapon in warfare.

**After discovery:** We can now build turreted vehicles. We also had to come up with a better gun which has helped us learn how to make all of our guns better.

### Mid-sized Buildings

- **Cost:** 58k research points
- **Needs buildings:** Vehicle Factory
- **Unlocks:** Apartment, Office Building, Pillbox, Weapons Factory, Oil Power Plant, Repair Facility, Shipyard, Special Forces (vehicle)
- **Tutorial mission:** from 4

> If we spend some time experimenting with the local equivilent of concrete and steel we should be able to build larger structures.

**After discovery:** We can now build medium sized buildings. And with some more work we should be able to build much larger buildings.

### Large Buildings

- **Cost:** 88k research points
- **Needs topics:** Mid-sized Buildings
- **Needs buildings:** Command Center, Weapons Factory
- **Unlocks:** Apartment, Office Building, Barracks, Bunker, Assault Factory, Nuclear Power Plant
- **Tutorial mission:** from 6

> With some of the new composites we should be able to come up with a steel strong enough to build large buildings.

**After discovery:** We can now build big buildings. We also learned a lot about making buildings stronger.

### Advanced Military Buildings

- **Cost:** 148k research points
- **Needs topics:** Heavy Vehicles, Large Buildings
- **Needs buildings:** Assault Factory
- **Unlocks:** Fort, Dread Factory, Warship Factory
- **Tutorial mission:** from 7

> The requirements for the new planned massive military structures will require some advanced construction techniques. We should be able to develop them.

**After discovery:** We now know how to build any building structure. This will be useful for our heavy factories and forts.

### Fortifications

- **Cost:** 88k research points
- **Needs topics:** Fire Control, Mid-sized Buildings
- **Unlocks:** Pillbox, Bunker, Fort
- **Tutorial mission:** from 7

> With some research we can determine what combination of concrete and steel plate will give us an effective housing for fortifications.

**After discovery:** We can now build walls for fortifications that can withstand significant shelling.

### Radio

- **Cost:** 48k research points
- **Unlocks:** Embassy
- **Tutorial mission:** from 4

> With the progress we have made in building electronic components locally we should be able to develop radios so we can have our units keep in touch with central command.

**After discovery:** You can now have radio contact (multiple independent windows of the map) with each unit. Just SHIFT click on the unit you want to center in its own window. (Or double click from the list of units.)

### Mail

- **Cost:** 48k research points
- **Needs topics:** Radio
- **Tutorial mission:** from 20

> We have talked to the other colonies and if we set up the infrastructure in our colony we can join their postal cooperative and send and receive mail with the other colonies.

**After discovery:** You can now send mail to and receive mail from the other colony leaders who have implemented mail. When you press send the letter is printed and then delivered by truck so it does not arrive instantly.

### E-mail

- **Cost:** 48k research points
- **Needs topics:** Mail
- **Tutorial mission:** from 20

> We have talked to the other colonies and if we build a radio packet system we can connect to their network to send e-mail.

**After discovery:** We have the infrastructure in place. You can now send e-mail that is received instantaneously by the receipient. You cannot chat because the connection has a very low bandwidth so it is presently e-mail only.

### Telephone

- **Cost:** 48k research points
- **Needs topics:** E-mail
- **Tutorial mission:** from 20

> If we upgeade our radio packet system to microwave links we will have the bandwidth to allow real-time chat with the other colonies.

**After discovery:** We have the microwave network operational. You can now chat with other colonies that have also upgraded to microwave.

### Gas Turbines

- **Cost:** 88k research points
- **Needs topics:** Mid-sized Buildings
- **Needs buildings:** Oil Well, Refinery
- **Unlocks:** Oil Power Plant
- **Tutorial mission:** from 8

> We should be able to design electrical generators that run on gasoline instead of coal. Gas is a lot cleaner and more efficient - if we can build it with the materials they have here.

**After discovery:** We can now build power generation plants that use gasoline to produce electricity.

### Nuclear Power

- **Cost:** 148k research points
- **Needs topics:** Large Buildings, Gas Turbines
- **Unlocks:** Nuclear Power Plant
- **Tutorial mission:** from 6

> We should be able to build a nuclear power plant. There is a lot we need to figure out but it should be possible to build one.

**After discovery:** We can now build a nuclear power plant. This would mean no more dependence on coal or gas to generate electricity.

### Bridge Building

- **Cost:** 98k research points
- **Needs topics:** Mid-sized Buildings
- **Needs buildings:** Weapons Factory, Assault Factory, Smelter
- **Tutorial mission:** from 6

> With a little work we should be able to come up with a way to build bridges.

**After discovery:** We can now build bridges. No longer will rivers stand in the way of our expansion.

### New Construction Techniques

- **Cost:** 88k research points
- **Needs topics:** Mid-sized Buildings
- **Needs buildings:** Command Center, Vehicle Factory
- **Tutorial mission:** from 7

> If we spent some time learning how to build buildings more efficiently instead of just working harder it could pay off for us in increased productivity.

**After discovery:** With what we have learned we should be able to complete buildings a little faster. However, there is quite a bit left to learn.

### Improved Construction Techniques

- **Cost:** 148k research points
- **Needs topics:** Large Buildings, New Construction Techniques
- **Needs buildings:** Weapons Factory
- **Tutorial mission:** from 8

> If we spent some more time learning how to build buildings more efficiently instead of just working harder it could pay off for us in increased productivity.

**After discovery:** With what we have learned we should be able to complete buildings a significantly faster. However, there is a bit left to learn.

### Adv. Construction Techniques

- **Cost:** 248k research points
- **Needs topics:** Advanced Military Buildings, Improved Construction Techniques
- **Needs buildings:** Dread Factory
- **Tutorial mission:** from 9

> If we spent some more time learning how to build buildings more efficiently instead of just working harder it could pay off for us in increased productivity.

**After discovery:** With what we have learned we should be able to complete buildings a lot faster. In fact, we now know everything there is to know about construction.

### New Manufacturing Processes

- **Cost:** 88k research points
- **Needs buildings:** Command Center, Lumber Mill, Smelter
- **Tutorial mission:** from 8

> If we spent some time learning how to build vehicles more efficiently instead of just working harder it could pay off for us in increased productivity.

**After discovery:** With what we have learned we should be able to complete vehicles a little faster. However, there is quite a bit left to learn.

### Improved Manufacturing Processes

- **Cost:** 148k research points
- **Needs topics:** New Construction Techniques, New Manufacturing Processes
- **Needs buildings:** Refinery
- **Tutorial mission:** from 8

> If we spent some more time learning how to build vehicles more efficiently instead of just working harder it could pay off for us in increased productivity.

**After discovery:** With what we have learned we should be able to complete vehicles a significantly faster. However, there is a bit left to learn.

### Adv. Manufacturing Processes

- **Cost:** 248k research points
- **Needs topics:** Improved Construction Techniques, Improved Manufacturing Processes
- **Tutorial mission:** from 9

> If we spent some more time learning how to build vehicles more efficiently instead of just working harder it could pay off for us in increased productivity.

**After discovery:** With what we have learned we should be able to complete vehicles a lot faster. In fact, we are now the world's expert on manufacturing.

### New Mining Technology

- **Cost:** 88k research points
- **Needs buildings:** Command Center, Lumber Mill, Coal Mine, Iron Mine
- **Tutorial mission:** from 7

> If we spent some time learning how to mine minerals more efficiently instead of just working harder it could pay off for us in increased productivity.

**After discovery:** With what we have learned we should be able to extract minerals a little faster. However, there is quite a bit left to learn.

### Advanced Mining Technology

- **Cost:** 148k research points
- **Needs topics:** New Mining Technology
- **Needs buildings:** Oil Well, Xilitium Mine
- **Tutorial mission:** from 9

> If we spent some more time learning how to mine minerals more efficiently instead of just working harder it could pay off for us in increased productivity.

**After discovery:** With what we have learned we should be able to extract minerals a lot faster. In fact, like teenagers, we know it all.

### Advanced Farming Methods

- **Cost:** 88k research points
- **Needs buildings:** Command Center, Farm
- **Tutorial mission:** from 8

> If we spent some more time learning how to farm more efficiently instead of just working harder it could pay off for us in increased productivity.

**After discovery:** With what we have learned we should be able to farm a lot more efficiently. In fact, we don't miss a single bushel of wheat.

### Radar

- **Cost:** 88k research points
- **Needs topics:** Fire Control
- **Needs buildings:** Command Center, Weapons Factory
- **Tutorial mission:** from 8

> We should be able to build a radar unit with the electronics industry we have developed.

**After discovery:** We are now mass-producing radar. These will be installed in all units built from now on increasing their spotting ability.

### Advanced Radar

- **Cost:** 148k research points
- **Needs topics:** Prop Planes, Radar
- **Needs buildings:** Assault Factory
- **Tutorial mission:** from 9

> With the recent breakthroughs in emitter technology we should be able to come up with a new radar antenna to increase the effective range of our units.

**After discovery:** We have significantly increased the range of our radar units. We will immediately start using these new radar antenna in all units built from now on.

### OTH Radar

- **Cost:** 248k research points
- **Needs topics:** Naval Construction, Advanced Radar
- **Needs buildings:** Dread Factory
- **Tutorial mission:** from 10

> We think we can come up with a more sophisticated radar design that can be built with the materials we have here.

**After discovery:** We have pushed up against the limits of what we can build with the limited resource and manufacturing base of our colony. We will use this new device in all units built from now on.

### Larger Barrels

- **Cost:** 88k research points
- **Needs topics:** Fire Control, Artillery
- **Needs buildings:** Pillbox, Assault Factory
- **Tutorial mission:** from 7

> With the new steel composites we should be able to cast larger gun barrels giving us a longer range.

**After discovery:** We have increased the size of all our gun barrels for all future units we build.

### Improved Gunpowder

- **Cost:** 148k research points
- **Needs topics:** Heavy Vehicles, Tanks, Larger Barrels
- **Needs buildings:** Bunker, Dread Factory
- **Tutorial mission:** from 8

> With some new mineral discoveries we should be able to increase the explosive power of the powder we use to fire shells increasing their range.

**After discovery:** The new gunpowder increased the range of our shells significantly. We will stock all new units with these new shells.

### Turbo Ignitors

- **Cost:** 248k research points
- **Needs topics:** Advanced Radar, Improved Gunpowder
- **Needs buildings:** Fort, Warship Factory
- **Tutorial mission:** from 9

> We think there may be a way to ignite more of the powder at once giving us a faster shell and therefore more distance.

**After discovery:** The new turbo ignitors are drastically increasing the range of our shells. They will be used in all shells given to new vehicles.

### HE Shells

- **Cost:** 88k research points
- **Needs topics:** Large Vehicles, Tanks, Mid-sized Buildings
- **Needs buildings:** Command Center, Weapons Factory
- **Tutorial mission:** from 7

> With some new mineral discoveries we should be able to increase the explosive power of the warheads in our shells.

**After discovery:** The new gunpowder increased the explosive power of our shells. We will stock all new units with these new shells.

### Enriched Shells

- **Cost:** 148k research points
- **Needs topics:** Heavy Vehicles, Artillery, Large Buildings, HE Shells
- **Needs buildings:** Pillbox, Assault Factory
- **Tutorial mission:** from 10

> If we build machinery to process heavy metals we can add enriched slugs to our shells increasing their firepower.

**After discovery:** The enriched shells we are producing increase the firepower of our units significantly. All new units will be stocked with the shells.

### Fuel-Air Explosive

- **Cost:** 248k research points
- **Needs topics:** Jet Planes, Advanced Military Buildings, Enriched Shells
- **Needs buildings:** Camp, Fort, Dread Factory
- **Tutorial mission:** from 11

> We think we can develop fuel-air explosive which would give our combat units a nice punch in battle.

**After discovery:** The fuel-air shells we have give our units an incredible offensive attack strength. We are loading these shells on all new units.

### Sandwiched Steel Armor

- **Cost:** 88k research points
- **Needs topics:** Large Vehicles, Tanks, Mid-sized Buildings
- **Needs buildings:** Command Center, Pillbox, Weapons Factory
- **Tutorial mission:** from 9

> If we test the different steel combinations we are producing in different combinations we should be able to improve the effectiveness of our armor.

**After discovery:** We have increased the defensive strength of our units slightly by improving the armor. This new armor will be used on all new units.

### Titanium Armor

- **Cost:** 148k research points
- **Needs topics:** Heavy Vehicles, Artillery, Large Buildings, Sandwiched Steel Armor
- **Needs buildings:** Bunker, Assault Factory
- **Tutorial mission:** from 10

> With some recent mineral discoveries we should be able to create titanium armor.

**After discovery:** We have successfully manufactured titanium armor significantly increasing the defensive capability of our units. We will use this new armor on all new units.

### Durallium Armor

- **Cost:** 248k research points
- **Needs topics:** Jet Planes, Advanced Military Buildings, Titanium Armor
- **Needs buildings:** Fort, Dread Factory
- **Tutorial mission:** from 11

> We think we can create a new super-armor. If successful this will make our units virtually impregnable.

**After discovery:** The new Durallium armor we have developed will drastically increase the defensive capability of all units using it. We will use this armor on all new units.

### Xilitium

- **Cost:** 78k research points
- **Needs buildings:** Refinery, Smelter
- **Unlocks:** Xilitium Mine
- **Tutorial mission:** from 9

> We have discovered a new mineral here that we have never seen before. We think it might have some very useful properities.

**After discovery:** With Xilitium we should be able to build some very powerful combat units that are a significant step above anything else on the field of battle.

### Precision Sights

- **Cost:** 148k research points
- **Needs topics:** Fire Control, Large Vehicles, Artillery
- **Needs buildings:** Command Center, Pillbox, Weapons Factory
- **Tutorial mission:** from 7

> Our sighting mechanisms are pretty crude which means we miss a lot of the time. With some work we could develop better gun sights.

**After discovery:** The new precision sights have improved our accuracy a little. They will be standard equipment on all new units.

### Laser Sights

- **Cost:** 248k research points
- **Needs topics:** Heavy Vehicles, Radar, Precision Sights
- **Needs buildings:** Bunker, Assault Factory
- **Tutorial mission:** from 9

> With our recent successful development of a laser we should be able to adapt that to our gun sights. This will increase our hit ratio.

**After discovery:** We have developed a laser sight that will significantly increase the accuracy of our units. We will install it in all new units.

### Radar Sights

- **Cost:** 320k research points
- **Needs topics:** Advanced Radar, Laser Sights
- **Needs buildings:** Camp, Fort, Dread Factory
- **Tutorial mission:** from 11

> We should be able to tie the radar to the gun using the radar to aim the gun. If this works it should improve our accuracy.

**After discovery:** We have developed a radar targeting device that greatly increases the accuracy of our guns. This is now being built in every new unit.

## Extra topics added by the Revival

These are not in the 1996 data. They are defined in code, so cost and prerequisites are not listed here. Most are upgrade lines where each level builds on the previous one.

### Composite Trusses ... Monofilament Spans (4 levels)

- **Composite Trusses:** Lightweight composite trusses let our bridges span 25% more water than the original design. *Result:* Composite trusses approved. Our engineers can now build bridges 25% longer.
- **Tensile Spans:** High-tension tensile members reach 50% farther across the water than the original design. *Result:* Tensile spans mastered. Our engineers can now build bridges 50% longer.
- **Suspension Lattice:** A self-bracing suspension lattice carries bridges 75% farther than the original design. *Result:* The suspension lattice is field-ready. Our engineers can now build bridges 75% longer.
- **Monofilament Spans:** Monofilament cabling, stronger than steel at a fraction of the weight, lets a single bridge span twice as much water as the original design. *Result:* Monofilament spans perfected. Our engineers can now build bridges twice as long.

### Servo-Loaders ... Grav-Assisted Hauling (3 levels)

- **Servo-Loaders:** Powered servo arms load and stow freight with no wasted space, letting trucks carry 20% more than a stock vehicle. *Result:* Servo-loaders are online. Our trucks now haul 20% more cargo.
- **Modular Cargo Pods:** Sealed modular pods lock together and stack tighter, raising truck capacity to 30% over stock. *Result:* Modular cargo pods are in service. Our trucks now haul 30% more cargo.
- **Grav-Assisted Hauling:** Gravitic load compensators let trucks bear far denser cargo, 40% over stock. *Result:* Grav-assisted hauling is operational. Our trucks now haul 40% more cargo.

### Fuel Injection ... Hydraulic Hybrid Drive (23 levels)

- **Fuel Injection:** Our engines still gulp fuel through crude carburetors. We should be able to meter each drop with proper injection and burn a good 5% less gas. *Result:* Fuel injection is working. Our vehicles stop dumping gas down the intake and burn about 5% less of it.
- **Lean-Burn Tuning:** We think we can tune the engines to run leaner, coaxing more travel out of every tank for another 4%. *Result:* The engines run lean and clean now. Our vehicles squeeze another 4% out of every tank.
- **Turbo Compounding:** All that hot exhaust just blows away. If we feed it back through a turbine we should recover another 4% of the fuel. *Result:* Turbo compounding is fitted. The exhaust that used to blow away now helps drive the wheels, saving another 4%.
- **Regenerative Braking:** Every time a vehicle slows down we throw away good energy as heat. We should be able to catch some of it back, worth about 3%. *Result:* Regenerative braking is installed. Our vehicles claw back the energy they used to burn off stopping, about 3% less gas.
- **Waste-Heat Recovery:** Our engines run hot enough to cook dinner on. We think we can scavenge that waste heat for a further 3%. *Result:* Waste-heat recovery is running. The heat that poured off our engines now does useful work, 3% less gas.
- **Better Spark Timing:** Our ignition timing is a guess at best. Dialing in the spark should burn the charge more completely for another 3%. *Result:* The spark timing is dialed in. A cleaner burn means our vehicles use 3% less gas.
- **Exhaust Reclamation:** There is still unburned fuel going out the tailpipe. We should be able to catch and re-burn it for another 2%. *Result:* Exhaust reclamation is online. What used to go out the pipe now goes back in the tank, 2% saved.
- **Synthetic Lubricants:** The local oils gum up in this climate. A proper synthetic lubricant should cut friction across the drivetrain for 2%. *Result:* Synthetic lubricants are in service. Nothing drags the way it used to, and we burn 2% less gas.
- **Low-Friction Bearings:** Our bearings are rougher than we would like. Polishing them to a low-friction finish should be good for another 2%. *Result:* Low-friction bearings are fitted. The wheels turn that much easier, saving another 2%.
- **Reduced Rolling Resistance:** Our wheels and tracks fight the ground the whole way. Trimming that rolling resistance should save another 2%, a full 30% by now. *Result:* Rolling resistance is down. Our vehicles roll freer than ever, a full 30% less gas than when we landed.
- **Fuel Additives:** The local crude is full of grit. A dose of the right additives should keep our engines from gumming up and save another 1%. *Result:* Fuel additives are in the mix. Our engines run cleaner on the local muck and burn 1% less (31% total).
- **Tighter Tolerances:** If our machinists shave the tolerances a little finer, the engines will leak a bit less power, worth about 1%. *Result:* The parts fit tighter now. A little less slop, a little less waste, 1% saved (32% total).
- **Low-Viscosity Oil:** A thinner oil would let everything spin easier once the engine warms up. We think that is good for another 1%. *Result:* We switched to a lighter oil. Everything spins a touch freer, 1% less gas (33% total).
- **Cleaner Fuel Filters:** Half the dirt on this planet ends up in our fuel lines. Finer filters should keep the injectors happy for another 1%. *Result:* Finer fuel filters are fitted. Cleaner fuel, happier injectors, 1% saved (34% total).
- **Lightweight Flywheels:** Our flywheels are heavier than they need to be. Shaving them down should free up about 1%. *Result:* Lighter flywheels are installed. Less dead weight to spin up, 1% less gas (35% total).
- **Idle Cutoff:** Vehicles sitting idle just drink fuel for nothing. A cutoff that stops the engine when they wait should save 1%. *Result:* Idle cutoff is fielded. Our vehicles stop guzzling while they sit around, 1% saved (36% total).
- **Coasting Governor:** On a downhill our engines keep pulling when they could just coast. A governor to ease off should be worth another 1%. *Result:* The coasting governor works. Our vehicles freewheel where they can instead of burning gas, 1% saved (37% total).
- **Fuel Preheating:** Cold fuel burns poorly in this thin air. Warming it before it hits the cylinder should wring out another 1%. *Result:* Fuel preheating is running. Even in the cold our engines burn every drop, 1% saved (38% total).
- **Variable Valve Timing:** Our valves open and shut on a fixed cam whether the engine is crawling or flat out. We should be able to let the timing shift with the load and save another 2%. *Result:* We can now shift the valve timing with the load. The engines breathe right at every speed and burn 2% less gas (40% total).
- **Cylinder Deactivation:** On an empty run half our cylinders are just along for the ride. We think we can shut them down when the load is light for another 2%. *Result:* Cylinder deactivation is working. Our engines drop to half their cylinders on the easy stretches, 2% saved (42% total).
- **Ceramic Cylinder Liners:** Our cylinder walls bleed heat straight into the coolant. Lining them with ceramic should keep that heat in the burn, and it's good for another 2%. *Result:* The ceramic liners are in service. The heat stays where it does work instead of going out the radiator, 2% less gas (44% total).
- **Two-Stage Turbocharging:** One turbo is always either too small or too big. However, if we stage a small one behind a large one we should cover the whole range and save another 2%. *Result:* The two-stage turbos are fitted. There's boost from idle to redline now and we burn 2% less gas (46% total).
- **Hydraulic Hybrid Drive:** We should be able to store the energy of a stop in a pressure accumulator and spend it pulling away again. It's heavy and it's a lot of plumbing, but it should be worth another 2%. *Result:* We now have hydraulic hybrid drive. Our vehicles launch on stored pressure instead of fuel, 2% saved (48% total).

### Tuned Drivetrains ... Inertial Dampeners (10 levels)

- **Tuned Drivetrains:** Tuned drivetrains deliver power more efficiently, moving every vehicle 2% faster. *Result:* Tuned drivetrains are fielded. Our vehicles move 2% faster.
- **High-Torque Gearing:** High-torque gearing puts more of the engine to the wheels and tracks, adding 2% speed. *Result:* High-torque gearing is installed. Our vehicles move faster still.
- **Lightweight Frames:** Lighter structural frames cut dead weight, adding another 2% to vehicle speed. *Result:* Lightweight frames are in service. Our vehicles pick up more speed.
- **Active Suspension:** Active suspension keeps wheels and tracks planted over rough ground, adding 2% speed. *Result:* Active suspension is online. Our vehicles move faster over any terrain.
- **Variable Transmission:** A variable transmission keeps engines in their power band, adding 2% speed. *Result:* Variable transmissions are fielded. Our vehicles gain more speed.
- **Aerodynamic Profiling:** Aerodynamic profiling trims drag across the fleet, adding 2% speed. *Result:* Aerodynamic profiling is complete. Our vehicles move faster.
- **Magnetic Bearings:** Frictionless magnetic bearings cut drivetrain losses, adding 2% speed. *Result:* Magnetic bearings are running. Our vehicles gain still more speed.
- **Composite Drivetrains:** Composite drivetrains shed weight and friction together, adding 2% speed. *Result:* Composite drivetrains are in service. Our vehicles move faster.
- **Vectored Thrust:** Vectored thrust adds a push where wheels and tracks cannot, adding 2% speed. *Result:* Vectored thrust is operational. Our vehicles surge ahead.
- **Inertial Dampeners:** Inertial dampeners shrug off acceleration losses, adding another 2% speed. *Result:* Inertial dampeners are installed. Our vehicles gain still more speed.

### Fluidic Drives ... Gyroscopic Stabilizers (2 levels)

- **Fluidic Drives:** Fluidic drivetrains smooth every power stroke, adding 1% vehicle speed. *Result:* Fluidic drives are fielded. Our vehicles move 1% faster.
- **Gyroscopic Stabilizers:** Gyroscopic stabilizers hold vehicles steady at pace, adding a final 1% speed. *Result:* Gyroscopic stabilizers are perfected. Our vehicles reach their top speed.

### Enhanced Sensors ... Orbital Uplink (4 levels)

- **Enhanced Sensors:** Refined sensor arrays extend our units' sight a little further. *Result:* Enhanced Sensors online. Our units see a bit further.
- **Deep-Scan Array:** Deep-scanning sensors push our sight range further still. *Result:* Deep-Scan Array online. Our units see further still.
- **Quantum Radar:** Quantum radar teases faint returns from the noise, extending sight a little more. *Result:* Quantum Radar online. Our units pick out targets further out.
- **Orbital Uplink:** An orbital uplink relays a top-down view, pushing sight to its practical limit. *Result:* Orbital Uplink online. Our units see as far as the hardware allows.

### Expanded Landing Bay ... Reinforced Landing Bay (2 levels)

- **Expanded Landing Bay:** Reworked internal bracing lets a landing craft ferry a third unit. *Result:* Expanded Landing Bay online. Landing craft now carry three units.
- **Reinforced Landing Bay:** A fully reinforced hold lets a landing craft ferry a fourth unit. *Result:* Reinforced Landing Bay online. Landing craft now carry four units.

### Hydraulic Fracturing ... Electrokinetic Recovery (7 levels)

- **Hydraulic Fracturing:** Our spent wells still hold oil we can't reach. If we fracture the rock with high pressure fluid we should be able to draw off 5 units a minute. *Result:* We can now fracture our spent wells. Turn one back on and an exhausted well gives up 5 units of oil a minute.
- **Horizontal Drilling:** A vertical bore only touches what lies straight beneath it. We should be able to drill sideways into the pockets it misses and take 7. *Result:* We are now drilling horizontally. Our fracked wells reach what the old bores missed and give 7.
- **Proppant Injection:** Our fractures close again as soon as the pressure comes off. Engineered proppant should hold them open for 9. *Result:* The new proppants hold our fractures open. Our fracked wells now give 9.
- **Microseismic Mapping:** We are fracturing blind and wasting half the effort on dead rock. Listening to the seismic echoes should find us the better seams and 11. *Result:* We can now map a seam by its own echoes. Our bores go where the oil is and the wells give 11.
- **Supercritical Extraction:** Some of the oil is bound to the rock and no pressure will shift it. A supercritical solvent should strip it loose for 13. *Result:* We have supercritical extraction working. It strips out oil that no pressure could move and the wells give 13.
- **Thermal Flooding:** The oil that is left clings too tightly to flow. However, if we flood the seam with steam we should be able to drive it out for 15. *Result:* We have the steam flood operational. Even the most spent wells give up 15 now.
- **Electrokinetic Recovery:** Even steam leaves oil behind in the tightest rock. We think we can walk it to the bore with a direct current and take 17. *Result:* We are now running a current through the seam. It draws out the oil the steam left behind and the wells give 17.

### Biomass Digestion ... Closed-Loop Biorefinery (6 levels)

- **Biomass Digestion:** Lets a refinery convert food into oil instead of oil into gas, rendering surplus food down to fuel oil. *Result:* Biomass digestion online. Refineries can now be toggled to convert food into oil instead of oil into gas.
- **Algae Bioreactors:** Algae bioreactors enrich the refinery's food-to-oil conversion, lifting its oil yield. *Result:* Algae bioreactors fielded. The refinery food-to-oil conversion yields more oil.
- **Enzymatic Cracking:** Enzymatic cracking breaks food stock down more completely, raising the food-to-oil yield again. *Result:* Enzymatic cracking in service. More oil from the same food.
- **Cellulosic Synthesis:** Cellulosic synthesis wrings oil from tougher food matter, improving the conversion further. *Result:* Cellulosic synthesis operational. Refinery food-to-oil yield climbs again.
- **Gene-Tuned Oilseed:** Gene-tuned oilseed feedstock pushes the refinery's food-to-oil yield higher still. *Result:* Gene-tuned oilseed adopted. Refinery food-to-oil yield rises further.
- **Closed-Loop Biorefinery:** A closed-loop biorefinery wastes nothing, maximizing the oil drawn from each unit of food. *Result:* Closed-loop biorefinery perfected. Maximum oil from every unit of food converted.

### Charcoal Kiln ... Fluidized-Bed Reactor (5 levels)

- **Charcoal Kiln:** A simple wood kiln chars lumber into coal: a toggled coal power plant stops generating power and converts 4 delivered lumber into 1 coal. *Result:* Charcoal kiln online. A coal power plant can be switched to char trucked-in lumber into coal at 4 lumber per coal (toggle per plant).
- **Retort Kiln:** Sealed retort kilns waste less of every log, cutting the kiln's recipe to 3 lumber for 1 coal. *Result:* Retort kilns fielded. Our kilns now need only 3 lumber per coal.
- **Continuous Carbonization:** Continuous carbonization lines keep the kiln burning around the clock instead of in batches. The recipe stays at 3 lumber for 1 coal, but the line is the groundwork for the pyrolysis refinery. *Result:* Continuous carbonization in service. Still 3 lumber per coal, but the pyrolysis refinery is now within reach.
- **Pyrolysis Refinery:** A full pyrolysis refinery captures the volatiles a kiln normally loses, cutting the recipe to 2 lumber for 1 coal. *Result:* Pyrolysis refinery fielded. Our kilns now need only 2 lumber per coal.
- **Fluidized-Bed Reactor:** A fluidized-bed reactor chars every scrap at once. The recipe holds at 2 lumber for 1 coal - this is the end of the ladder, not a further saving. *Result:* Fluidized-bed reactor perfected. The kiln line is complete at 2 lumber per coal.

### New Research Methods ... Parallel Research Teams (5 levels)

- **New Research Methods:** If we spent some time learning how to run our Research Institutes more efficiently instead of just working harder it could pay off for us in increased productivity. *Result:* With what we have learned we should be able to complete our research a little faster. However, there is quite a bit left to learn.
- **Precision Instruments:** Our Research Institutes are still working with the instruments we brought with us. We should be able to build proper ones here and learn more from every experiment. *Result:* We have the new instruments in place. Our researchers get a clean reading the first time and we complete our research significantly faster. However, there is still a good bit left to learn.
- **Scientific Computing:** Our researchers spend more of their time working through their figures than running experiments. If we put our computers on the numbers they could get on with the science. *Result:* We can now put our computers on the numbers. Our researchers are free of their figures and we complete our research a lot faster. However, there is a bit left to learn.
- **Automated Test Benches:** Our test benches stand idle every night when the shift goes home. We should be able to run them unattended and keep our experiments going around the clock. *Result:* We have the test benches running unattended. The work doesn't stop when the shift goes home and we complete our research much faster. However, there is not much left to learn.
- **Parallel Research Teams:** We have our researchers all working the same problem one at a time. If we split them into teams working in parallel we could chase several answers at once. *Result:* We are now running our researchers in parallel teams. Chasing several answers at once has drastically increased the pace of our research. In fact, our Research Institutes now spend more time writing up results than getting them.

### Mantle Boreholes ... Continuous Deep Extraction (5 levels)

- **Mantle Boreholes:** Our revived mines only ever scratched the crust. If we bore down past it we should be able to reach ore the shafts never touched and take 11 units a minute. *Result:* We can now bore past the crust. Our exhausted iron mines give up 11 units of iron a minute.
- **Diamond Drill Strings:** Our drill strings blunt themselves on mantle rock and don't last a week before re-tipping. Diamond strings should keep them cutting for 12. *Result:* The diamond strings are in service. Our bores cut mantle rock for days without stopping and the mines give 12.
- **Magma-Assisted Smelting:** There is heat enough at the bore face to work the ore where it lies. We should be able to smelt it down there and bring up 13. *Result:* We can now smelt the ore at the bore face. The heat down there does the work for us and the mines give 13.
- **Seismic Ore Imaging:** We are boring into whatever lies beneath us and hoping. However, seismic imaging should steer us into the better ore bodies for 14. *Result:* We have seismic ore imaging working. Our bores find the ore instead of hunting for it and the mines give 14.
- **Continuous Deep Extraction:** Our bores stop every time the cutting head comes up. A continuous head should keep them advancing around the clock for 15. *Result:* We are now cutting around the clock. The deep bores don't stop any more and the mines give 15.

### Base-Bleed Shells ... Blast Shielding (3 levels)

- **Base-Bleed Shells:** We think we can fit a small gas generator into the base of a shell to fill in the drag behind it. That should buy our guns a little more distance than the turbo ignitors alone. *Result:* The base-bleed shells carry a little further than anything we have fired so far. We will stock all new units with them.
- **Tandem Warheads:** If we set a second charge behind the first our shells should defeat armor that stops a single warhead. It should give our units a little more punch. *Result:* The tandem warheads give our units a little more offensive strength. We are loading these shells on all new units.
- **Blast Shielding:** With some work we should be able to hang spaced plate on our buildings so a shell breaks up before it reaches the wall behind it. Our structures would take less damage from enemy fire. *Result:* The blast shielding is up. Every building we own takes significantly less damage from enemy fire, not just the ones we build from here on.

### Reactor Uprate ... Closed Fuel Cycle (5 levels)

- **Reactor Uprate:** Our reactors are run well inside their margins because we did not trust the first cores we cast. Now that we do, we should be able to open them up and draw more power from every plant. *Result:* The uprate is done. Every nuclear plant we own puts out more power than it did, and the ones we build from here on start that way.
- **Improved Control Rods:** The control rods we started with are crude and we hold the pile back to stay safe. Finer rods would let us run the reactors hotter without losing the margin. *Result:* The new control rods are in. Our reactors run hotter and give us more power for the same fuel.
- **Breeder Cycle:** The spent fuel we pull out still has most of its energy in it. If we breed it back into fuel we can keep the piles running harder for longer. *Result:* The breeder cycle is running. We are making fuel faster than we burn it and our nuclear plants give more power again.
- **Fast Neutron Core:** A fast neutron core burns the heavier waste our thermal piles leave behind. It is harder to hold steady but there is a lot more power in it. *Result:* The fast neutron cores are online. They burn what the old piles threw away and our nuclear plants give more power still.
- **Closed Fuel Cycle:** If we close the fuel cycle nothing leaves the plant but electricity. Everything we dig up gets burned, and the piles run harder than we built them to. *Result:* The fuel cycle is closed. Nothing leaves our nuclear plants but electricity, and they give more power than we thought those piles had in them.

### Shaped Liners ... Reactive Facing (6 levels)

- **Shaped Liners:** A copper liner pressed into the right cone turns the charge into a jet instead of a blast. It is a small gain on top of the tandem rounds but it is a real one. *Result:* The shaped liners are in production. Our shells hit a little harder than the tandem rounds did. We are loading them on all new units.
- **Kinetic Penetrators:** A dense dart carries its energy further into the plate than any explosive we pack behind it. We would be trading blast for penetration and coming out a little ahead. *Result:* The kinetic penetrators work. Our units hit a little harder again, and against armor rather better than the numbers suggest. All new units carry them.
- **Thermobaric Cores:** A thermobaric core keeps burning after the case opens instead of spending itself at once. The gain is getting small now, but our gunners will take it. *Result:* The thermobaric cores are loaded. The gain is small now but our shells do hit harder. All new units are stocked with them.
- **Guided Shells:** We can put the radar sights on the shell itself and let it correct on the way in. There is not much left to win in a shell this size, but a round that steers itself will take what there is. *Result:* The guided shells are in service. They correct themselves on the way in and our units hit a little harder for it. We are loading them on all new units.
- **Spall Liners:** Shells that fail to hole a wall still knock plate off the inside of it, and that is what hurts the people working in there. A liner catches the fragments. *Result:* The spall liners are fitted. Every building we own takes less damage again, and the crews inside come through a shelling in better shape.
- **Reactive Facing:** Plate that fires back into the jet as it forms will blunt a shaped charge before it reaches the wall. It is heavy and awkward and we would only do it now. *Result:* The reactive facing is up on every building we own. Our structures take less damage still, and a shaped charge no longer gets the bite out of a wall it used to.

### Drive-Core Resonance ... Full-Spectrum Resonance (6 levels)

- **Drive-Core Resonance:** Every one of those ships came down on the same kind of core. If we hit the right frequency it will ring, and we will hear which way it rang from. *Result:* We can make their drive cores ring. Our Command Centers can now run a Resonance Sweep and take a bearing on one enemy ship at a time.
- **Phase-Locked Return:** We hear the ship but we see nothing around it. If we lock onto the phase of the return we could read the ground it is standing on as well. *Result:* The phase lock holds. A sweep now lights the ground immediately around the ship it finds, not just the ship.
- **Harmonic Triangulation:** One bearing gives us a point. Reading the harmonics off several of our own emitters at once would let us work outward and see a good deal more of the ground. *Result:* Harmonic triangulation is working. Our sweeps now open up a good deal more ground around each ship we find.
- **Standing-Wave Imaging:** The return sets up a standing wave across the whole site. If we can image that wave properly we will see much further out from the ship than we do now. *Result:* We can image the standing wave. Our sweeps now show much more of the ground around the ships they locate.
- **Core Echo Mapping:** The echo off the core carries the shape of everything it passed on the way back. Mapping that echo should open the ground out well past the ship itself. *Result:* The echo mapping is running. A sweep now opens the ground well out past the ship itself.
- **Full-Spectrum Resonance:** If we open the emitter across the full spectrum at once we will get back everything there is to get. It will drink power like nothing we have built, but we will see their whole position. *Result:* Full-spectrum resonance is in service. A sweep now lays open their whole position around the ship, for as long as the emitter can hold it.

### Pontoon Bridges

- **Pontoon Bridges:** Light floating pontoon spans let our engineers bridge narrow water early, at half the reach of full bridge engineering. *Result:* Pontoon bridges are ready. Our engineers can now bridge short stretches of water.

### Coal Liquefaction

- **Coal Liquefaction:** Fischer-Tropsch synthesis cracks coal into liquid fuel: a toggled oil power plant stops generating power and turns 3 delivered coal into 1 oil. *Result:* Coal liquefaction online. An oil power plant can be switched to crack trucked-in coal into oil (toggle per plant).

### Slash and Burn

- **Slash and Burn:** Fire the undergrowth and take the whole stand at once instead of thinning it: a toggled sawmill cuts at 250% of its normal rate. The forest it clears does not grow back, and when the last of it is down the mill is worth nothing. *Result:* Slash and burn permitted. A sawmill can be switched to cut at 250% -- but it PERMANENTLY destroys the forest around it, and that cannot be undone (toggle per mill).

### Catalytic Coal Cracking

- **Catalytic Coal Cracking:** A better catalyst bed should let our plants squeeze the same oil from less coal, dropping the recipe to 2 coal for 1 oil. It will take a fortune in research to perfect. *Result:* Catalytic cracking is dialed in. A liquefying oil plant now makes 1 oil from just 2 delivered coal instead of 3.

