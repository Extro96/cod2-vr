// Test range of the tank: the desert of "libya" with the player in the Crusader, targets that do not shoot and come back once
// destroyed, one that drives to and fro, and gates to drive through. Written for the VR mod; the map around it is made from
// the player's own game files by carte_char.py, which also reads the places of target() and gate() below.
main()
{
	// _tank.gsc calls this at each shell of the player's tank that hits, in a level of this name
	level.hitbyplayervehicle = false;
	level.hitbyplayervehiclethread = ::nothing;
	setcvar("debug_vehiclegod", "on");	// the player's tank cannot be destroyed

	precacheModel("xmodel/prop_barrel_green");
	precacheModel("xmodel/prop_barrel_benzin");
	maps\_crusader::main("xmodel/vehicle_crusader2");
	maps\_crusader::main("xmodel/vehicle_crusader2_viewmodel");
	maps\_crusader_player::main("xmodel/vehicle_crusader2");
	maps\_crusader_player::main("xmodel/vehicle_crusader2_viewmodel");
	maps\_panzer2::main("xmodel/vehicle_panzer_ii");
	maps\libya_fx::main();
	maps\_load::main();
	setExpFog(.0000144, 100/255, 70/255, 50/255, 0);

	while (!isdefined(level.playervehicle))
		wait .05;
	wait 1;
	// the machine gun on the turret is in the player's eyes: the mission takes it away too
	if (isdefined(level.playervehicle.mgturret) && isdefined(level.playervehicle.mgturret[1]))
		level.playervehicle.mgturret[1] delete();

	level.start = level.player.origin + (0, 0, 60);
	level.hits = 0;
	level.kills = 0;
	thread target("proche", -51765, 5736, 90);
	thread target("moyenne", -50265, 6900, 90);
	thread target("lointaine", -47450, 6900, 90);
	thread target("mobile", -49515, 4000, 90, "char0");

	level.gates = [];
	gate("1", -52300, 4700);
	gate("2", -51700, 4300);
	gate("3", -51100, 4700);
	gate("4", -50500, 4300);
	gate("5", -49900, 4700);
	thread course();

	println("char: pret");
	iprintlnbold("Terrain d'essai du char");
	wait 4;
	iprintlnbold("Le point montre ou va la tourelle, la marque ou part l'obus");
	wait 5;
	iprintlnbold("Cibles devant a 40, 80 et 150 m, et un char qui roule a 95 m");
	wait 5;
	iprintlnbold("Slalom entre les barils, a droite");
}

nothing()
{
}

ground(x, y)
{
	return bulletTrace((x, y, 800), (x, y, -1500), false, undefined)["position"];
}

inSight(v)
{
	hit = bulletTrace(level.start, v.origin + (0, 0, 50), true, level.playervehicle)["entity"];
	return isdefined(hit) && hit == v;
}

metres(at)
{
	return int(distance(level.player.origin, at) / 39.37 + .5);
}

// A Panzer II side on, back at its place 8 seconds after it is destroyed.
target(name, x, y, yaw, path)
{
	tries = 0;
	placed = false;
	px = x;
	py = y;
	for (;;)
	{
		s = spawnstruct();
		s.count = 1;
		s.classname = "script_vehicle";
		s.model = "xmodel/vehicle_panzer_ii";
		s.targetname = "cible_" + name;
		s.vehicletype = "panzer2";
		s.simpletype = "tank";
		s.origin = ground(px, py) + (0, 0, 32);
		s.angles = (0, yaw, 0);
		s.script_team = "axis";
		s.script_turret = 0;	// it does not shoot
		s.script_nomg = 1;
		s.script_badplace = 0;
		s.script_avoidvehicles = 0;
		s.script_startinghealth = 900;	// one shell on its side (1000)
		if (isdefined(path))
			s.target = path;
		v = maps\_vehicle::vehicle_spawn(s);
		if (!isdefined(path))
		{
			// at some places of this desert the shells go through a tank made there, and houses hide others from where the player starts:
			// another place near it then
			wait .1;
			if (tries < 30 && (ground(v.origin[0], v.origin[1])[2] < v.origin[2] + 40 || (!placed && !inSight(v))))
			{
				println("char: " + name + " pas a " + v.origin);
				v notify("delete");
				wait .05;
				v delete();
				tries++;
				px = x + (tries % 5) * 150;
				py = y + int(tries / 5) * 200;
				continue;
			}
		}
		println("char: " + name + " a " + v.origin + ", essais " + tries);
		tries = 0;
		placed = true;
		v thread hits(name);
		v thread over("death");
		if (isdefined(path))
		{
			v thread over("reached_end_node");
			thread maps\_vehicle::gopath(v);
		}
		v waittill("over", why);
		println("char: " + gettime() + " " + name + " " + why);
		if (why == "death")
		{
			level.kills++;
			iprintlnbold("Cible " + name + " detruite a " + metres(v.origin) + " m");
			wait 8;
		}
		if (isdefined(v))
		{
			forget(v);
			v notify("fire extinguish");	// its flames would stay there, on the next one
			v notify("delete");
			wait .05;
			v delete();
		}
		wait .5;
	}
}

over(why)
{
	self endon("over");
	self waittill(why);
	self notify("over", why);
}

// the game keeps the wrecks in a list
forget(v)
{
	if (!isdefined(level.vehiclecorpses))
		return;
	left = [];
	for (i = 0; i < level.vehiclecorpses.size; i++)
		if (isdefined(level.vehiclecorpses[i]) && level.vehiclecorpses[i] != v)
			left[left.size] = level.vehiclecorpses[i];
	level.vehiclecorpses = left;
}

hits(name)
{
	self endon("over");
	for (;;)
	{
		self waittill("damage", amount, attacker, direction, point);
		level.hits++;
		println("char: " + gettime() + " touche " + name + " degats " + amount + " point " + point + " cible " + self.origin + " reste " + self.health);
		iprintln("Touche a " + metres(self.origin) + " m");
	}
}

// Two barrels to drive between, 260 units apart; the tank is about 110 wide. No shock with them: they are only marks.
gate(name, x, y)
{
	for (i = -1; i < 2; i += 2)
	{
		b = spawn("script_model", ground(x, y + i * 130));
		if (i < 0)
			b setModel("xmodel/prop_barrel_green");
		else
			b setModel("xmodel/prop_barrel_benzin");
	}
	level.gates[level.gates.size] = (x, y, 0);
}

// The gates in their order, and the time from the first to the last.
course()
{
	for (;;)
	{
		began = 0;
		for (i = 0; i < level.gates.size; i++)
		{
			for (;;)
			{
				at = level.playervehicle.origin;
				if (distance((at[0], at[1], 0), level.gates[i]) < 130)
					break;
				wait .05;
			}
			if (!i)
				began = gettime();
			iprintln("Porte " + (i + 1) + " sur " + level.gates.size);
		}
		iprintlnbold("Slalom fini en " + int((gettime() - began) / 1000) + " secondes");
		wait 5;
	}
}
