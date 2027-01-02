// Test range: every hand weapon of the campaign in a ring around the player, no enemies, endless reserve ammo.
// Written for the VR mod; the map around it is made from the player's own game files by carte.py.
main()
{
	level.weapons = [];
	add("tt30"); add("luger"); add("colt"); add("webley");
	add("ppsh"); add("pps42"); add("mp40"); add("sten"); add("thompson"); add("mp44"); add("bar"); add("bren");
	add("m1carbine"); add("m1garand"); add("svt40"); add("g43"); add("kar98k"); add("mosin_nagant"); add("enfield"); add("springfield");
	add("kar98k_sniper"); add("mosin_nagant_sniper"); add("g43_sniper"); add("enfield_scope");
	add("panzerschreck");	// no panzerfaust: the game has no view model of it (the campaign never gives one) and would crash with it in the hand
	// every faction's grenades: one kind of each class is carried at a time (the lower back, the left hip)
	level.frags = [];
	level.smokes = [];
	nade("frags", "fraggrenade", "Grenade americaine Mk 2", "weapon_mk2fraggrenade");
	nade("frags", "mk1britishfrag", "Grenade britannique Mk 1", "weapon_mk1grenade");
	nade("frags", "RGD-33russianfrag", "Grenade russe RGD-33", "weapon_russian_handgrenade");
	nade("frags", "Stielhandgranate", "Grenade allemande Stielhandgranate", "weapon_nebelhandgrenate");
	nade("smokes", "smoke_grenade_american", "Fumigene americain AN-M8", "weapon_us_smoke_grenade");
	nade("smokes", "smoke_grenade_british", "Fumigene britannique No. 77", "weapon_brit_smoke_grenade");
	nade("smokes", "smoke_grenade_russian", "Fumigene russe RDG-1", "weapon_brit_smoke_grenade");
	nade("smokes", "smoke_grenade_german", "Fumigene allemand Nebelhandgranate", "weapon_nb39_smokegrenade");
	precacheItem("binoculars");
	precacheItem("potato");
	precacheModel("xmodel/viewmodel_hands_russian");

	setExpFog(0.00015, 0.9, 0.95, 1, 0);

	precacheModel("xmodel/military_sandbag_desert_single_flat");
	precacheModel("xmodel/military_sandbag_desert_single_bent");
	precacheModel("xmodel/prop_barrel_green");
	precacheModel("xmodel/prop_barrel_benzin");
	level.yaw = 183.8;	// down the street, 40 m without anything in the way

	level.player = getent("player", "classname");
	level.player setViewmodel("xmodel/viewmodel_hands_russian");
	level.player giveWeapon("binoculars");
	level.player giveWeapon("tt30");
	level.player giveWeapon("ppsh");
	carry(level.smokes, 0);
	carry(level.frags, 0);
	level.player switchToWeapon("tt30");

	// the weapons on 300 degrees, the way to the grenade targets left open in front
	// a grenade at one's feet is an accident here, not the end of the session
	level.player.maxhealth = 100000;
	level.player.health = 100000;

	center = level.player.origin;
	for (i = 0; i < level.weapons.size; i++)
	{
		yaw = level.yaw + 30 + 300.0 * i / (level.weapons.size - 1);
		thread rack(level.weapons[i], along(center, yaw, 105) + (0, 0, 34), yaw);
	}
	// the grenades along the wall on the left, away from the weapons: the explosive ones, then the smoke ones
	for (i = 0; i < 4; i++)
	{
		thread nade_place(level.frags, i, getent("nade" + i, "targetname"));
		thread nade_place(level.smokes, i, getent("nade" + (i + 4), "targetname"));
	}
	thread ammo();
	thread grenade_range(center);
	if (getcvar("vr_nade") == "all") thread nade_tour(0);
	if (getcvar("vr_nade") == "smoke") thread nade_tour(4);
	if (getcvar("vr_nade") == "potato") thread potatoes();
	if (getcvar("vr_nade") == "pick") thread nade_pick();
	if (getcvar("vr_nade") == "guns") thread gun_pick(center);
	if (getcvar("vr_nade") == "aim") thread aim_tour();
	if (getcvar("vr_nade") == "binoc") thread binoc_report();
	if (getcvar("vr_nade") == "ring") thread ring_pick(center);
	mode = getcvar("vr_nade");
	if (mode == "turret" || mode == "turret30")
	{
		gun = "mg42_bipod_stand"; model = "xmodel/weapon_mg42";
		if (mode == "turret30") { gun = "30cal_stand"; model = "xmodel/weapon_30cal"; }
		precacheTurret(gun);
		precacheModel(model);
		thread turret(center, gun, model);
	}
	else for (i = 0; i < 2; i++)	// the ones under the ground (carte.py) are only there for spawnTurret
	{
		spare = getent("turret_script" + i, "targetname");
		if (isdefined(spare)) spare delete();
	}
	if (getcvar("vr_tour") != "") thread tour();
	println("vrtest: ready, " + level.weapons.size + " weapons");
}

add(name)
{
	precacheItem(name);
	level.weapons[level.weapons.size] = name;
}

nade(class, name, text, model)
{
	precacheItem(name);
	precacheModel("xmodel/" + model);
	n = spawnstruct();
	n.name = name;
	n.text = text;
	n.model = model;
	if (class == "frags") level.frags[level.frags.size] = n;
	else level.smokes[level.smokes.size] = n;
}

// The player carries this kind and none of the others of its class.
carry(kinds, n)
{
	for (i = 0; i < kinds.size; i++)
		if (i != n) level.player takeWeapon(kinds[i].name);
	level.player giveWeapon(kinds[n].name);
	level.player giveMaxAmmo(kinds[n].name);
	level.player switchToOffhand(kinds[n].name);
	if (kinds[0].name == level.frags[0].name) level.frag = kinds[n].name;
	else level.smoke = kinds[n].name;
}

// One place on the wall: a hand's grip at it (or the use button, pointing at it) and it is carried instead of the other one
// of its class. A trigger_use of the map (carte.py): the game itself does not let grenades be exchanged as weapons are.
nade_place(kinds, n, trig)
{
	prop(kinds[n].model, trig.origin, 0);
	while (1)
	{
		trig waittill("trigger");
		carry(kinds, n);
		println("vrtest: " + kinds[n].name + " taken");
		iprintlnbold(kinds[n].text);
		wait 0.5;
	}
}

// vr_nade all, or smoke (with FakeHands=3; smoke: LowerBack=smokegrenade too): every kind in turn, the next one after each throw.
nade_tour(first)
{
	for (i = first; i < 8; i++)
	{
		if (i < 4) carry(level.frags, i);
		else carry(level.smokes, i - 4);
		println("vrtest: carries " + level.frag + " / " + level.smoke);
		level waittill("thrown");
		wait 0.4;
	}
}

// vr_nade potato (with FakeHands=3): potatoes instead of the grenades, and some lying beside the player at the height of the
// belt, as the crates of the training (maps/moscow.gsc).
potatoes()
{
	for (i = 0; i < level.frags.size; i++)
		level.player takeWeapon(level.frags[i].name);
	level.player giveWeapon("potato");
	level.player giveMaxAmmo("potato");
	level.player switchToOffhand("potato");
	level.frag = "potato";
	level.potato = [];
	at = level.player.origin + (0, 0, 32);
	while (1)
	{
		for (i = 0; i < 2; i++)
			if (!isdefined(level.potato[i]))
				level.potato[i] = spawn("weapon_potato", along(at, level.yaw + 90 + 180 * i, 24), 1);
		wait 0.5;
	}
}

// vr_nade pick (with FakeHands=4): each place of the grenades in turn.
nade_pick()
{
	wait 1;
	for (i = 0; i < 8; i++)
	{
		at = getent("nade" + i, "targetname").origin;
		println("vrtest: at the grenade " + i);
		look(ground(at + (0, 20, 0)) + (0, 0, 1), 270, 0);
		wait 1.6;
	}
}

// vr_nade guns (with FakeHands=4): in front of weapons of the ring in turn, taken by both hands; twice with one weapon
// less, so that a shoulder is free.
gun_pick(center)
{
	wait 1;
	for (i = 0; i < 6; i++)
	{
		n = i * 2 + 4;
		yaw = level.yaw + 30 + 300.0 * n / (level.weapons.size - 1);
		if (i == 2) level.player takeWeapon(level.player getWeaponSlotWeapon("primary"));
		if (i == 4) level.player takeWeapon(level.player getWeaponSlotWeapon("primaryb"));
		println("vrtest: at " + level.weapons[n] + ", slots " + guns());
		look(ground(along(center, yaw, 85)) + (0, 0, 1), yaw, 0);
		wait 1.6;
		println("vrtest: after it, slots " + guns());
	}
	println("vrtest: guns done");
}

// vr_nade ring (with FakeHands=4): every other weapon faced in turn, from 1.5 m.
ring_pick(center)
{
	wait 1;
	for (n = 1; n < level.weapons.size; n += 2)
	{
		yaw = level.yaw + 30 + 300.0 * n / (level.weapons.size - 1);
		println("vrtest: at " + level.weapons[n] + ", slots " + guns());
		look(ground(along(center, yaw, 45)) + (0, 0, 1), yaw, 0);
		wait 0.4;
	}
	println("vrtest: ring done");
}

// vr_nade turret, or turret30 (with FakeHands=12): an MG42, or a .30 cal, on its bipod in front of the player, down the street.
turret(center, weapon, model)
{
	wait 1;
	at = ground(along(center, level.yaw, 70)) + (0, 0, 40);
	gun = spawnTurret("misc_turret", at, weapon);
	gun setModel(model);
	gun.angles = (0, level.yaw, 0);
	gun setleftarc(45);
	gun setrightarc(45);
	gun settoparc(40);
	gun setbottomarc(40);
	look(ground(along(at, level.yaw, -60)) + (0, 0, 1), level.yaw, 0);
	println("vrtest: turret at " + at);
}

// vr_nade binoc (with FakeHands=9): the place spotted through the binoculars, found as maps/_artillery.gsc does.
binoc_report()
{
	while (1)
	{
		level.player waittill("binocular_fire");
		from = level.player getEye();
		hit = bulletTrace(from, from + maps\_utility::vectorScale(anglesToForward(level.player getplayerangles()), 100000), false, undefined);
		println("vrtest: binoculars spot " + hit["position"] + " from " + from + ", " + distance(from, hit["position"]) + " units away");
	}
}

// vr_nade aim (with FakeHands=7): every weapon of the ring in the hand in turn, 4.5 s each.
aim_tour()
{
	wait 2;
	level.player takeWeapon("ppsh");
	last = "tt30";
	for (i = 0; i < level.weapons.size - 1; i++)	// not the rocket launcher
	{
		n = level.weapons[i];
		if (n != last)
		{
			level.player takeWeapon(last);
			level.player giveWeapon(n);
			level.player switchToWeapon(n);
		}
		last = n;
		println("vrtest: aim " + n);
		wait 4.5;
	}
	println("vrtest: aim done");
}

guns()
{
	return level.player getWeaponSlotWeapon("primary") + " / " + level.player getWeaponSlotWeapon("primaryb") + ", in the hand " + level.player getCurrentWeapon();
}

// One place of the ring: the weapon stands there muzzle up, and another one comes 2 s after it was taken.
rack(name, origin, yaw)
{
	while (1)
	{
		item = spawn("weapon_" + name, origin, 1);	// 1 = suspended: it does not fall
		item.angles = (-90, yaw, 0);
		while (isdefined(item))
			wait 0.5;
		println("vrtest: " + name + " taken");
		wait 2;
		thread sweep(name, origin);
	}
}

// The weapons the player put down in exchange go away, so that they do not pile up.
sweep(name, origin)
{
	wait 10;
	for (i = 0; i < level.weapons.size; i++)
	{
		items = getentarray("weapon_" + level.weapons[i], "classname");
		for (j = 0; j < items.size; j++)
			if (items[j].origin[2] < origin[2] - 12)
				items[j] delete();
	}
}

// The reserve is kept full; the magazine is not touched, so reloading is still needed.
ammo()
{
	while (1)
	{
		weapon = level.player getWeaponSlotWeapon("primary");
		if (weapon != "none") level.player giveMaxAmmo(weapon);
		weapon = level.player getWeaponSlotWeapon("primaryb");
		if (weapon != "none") level.player giveMaxAmmo(weapon);
		level.player giveMaxAmmo(level.frag);
		level.player giveMaxAmmo(level.smoke);
		level.player.health = level.player.maxhealth;
		wait 1;
	}
}

along(origin, yaw, dist)
{
	return origin + maps\_utility::vectorScale(anglesToForward((0, yaw, 0)), dist);
}

ground(origin)
{
	trace = bulletTrace(origin + (0, 0, 60), origin - (0, 0, 200), false, undefined);
	return trace["position"];
}

prop(model, origin, yaw)
{
	ent = spawn("script_model", origin);
	ent setModel("xmodel/" + model);
	ent.angles = (0, yaw, 0);
	return ent;
}

// ---- Grenades: targets on the ground at known distances, windows, and the measure of every throw ----
grenade_range(center)
{
	level.targets = [];
	level.windows = [];
	for (m = 10; m <= 30; m += 5)
	{
		t = spawnstruct();
		t.metres = m;
		t.origin = ground(along(center, level.yaw, m * 39.37));
		// a circle of sandbags, 1 m in radius, one bag in the middle; a barrel on each side shows the line from afar
		for (a = 0; a < 360; a += 45)
			prop("military_sandbag_desert_single_flat", ground(along(t.origin, a, 39.37)), a + 90);
		prop("military_sandbag_desert_single_bent", t.origin, level.yaw);
		model = "prop_barrel_green";
		if (m % 10 == 0) model = "prop_barrel_benzin";
		prop(model, ground(along(t.origin, level.yaw + 90, 75)), 0);
		prop(model, ground(along(t.origin, level.yaw - 90, 75)), 0);
		level.targets[level.targets.size] = t;
		println("vrtest: target " + m + " m at " + t.origin);
	}
	windows();
	while (1)
	{
		nades = getentarray("grenade", "classname");
		for (i = 0; i < nades.size; i++)
			if (!isdefined(nades[i].followed))
			{
				nades[i].followed = true;
				thread follow(nades[i]);
			}
		wait 0.05;
	}
}

windows()
{
	// @WINDOWS@ (carte.py)
}

// origin = middle of the opening, yaw = across the wall, half width and half height in inches
window(name, origin, yaw, halfwidth, halfheight)
{
	w = spawnstruct();
	w.name = name; w.origin = origin; w.yaw = yaw; w.halfwidth = halfwidth; w.halfheight = halfheight;
	level.windows[level.windows.size] = w;
}

follow(nade)
{
	level notify("thrown");
	from = level.player.origin;
	pos = nade.origin;
	through = undefined;
	while (isdefined(nade))
	{
		last = pos;
		pos = nade.origin;
		w = crossed(last, pos);
		if (isdefined(w)) through = w;
		wait 0.05;
	}
	if (isdefined(through))
	{
		println("vrtest: through the window " + through.name);
		if (behind(through, pos))
			iprintlnbold("Fenetre " + through.name + " : reussi");
		else
			iprintlnbold("Fenetre " + through.name + " : entree, puis ressortie");
	}
	best = undefined;
	for (i = 0; i < level.targets.size; i++)
		if (!isdefined(best) || distance(pos, level.targets[i].origin) < distance(pos, best.origin))
			best = level.targets[i];
	off = distance(pos, best.origin);
	if (off < 200)
	{
		// how far beyond the target, and how far to its right, as seen from where it was thrown
		dir = vectorNormalize((best.origin[0] - from[0], best.origin[1] - from[1], 0));
		d = pos - best.origin;
		beyond = d[0] * dir[0] + d[1] * dir[1];
		right = d[0] * dir[1] - d[1] * dir[0];
		text = "trop long de ";
		if (beyond < 0) { text = "trop court de "; beyond = 0 - beyond; }
		side = " m, a droite de ";
		if (right < 0) { side = " m, a gauche de "; right = 0 - right; }
		iprintlnbold("Cible " + best.metres + " m : a " + metres(off) + " m du centre");
		iprintlnbold(text + metres(beyond) + side + metres(right) + " m");
	}
	else if (!isdefined(through))
		iprintlnbold("Lancer de " + metres(distance(from, pos)) + " m, hors des cibles");
	println("vrtest: grenade at " + pos + ", " + metres(off) + " m from target " + best.metres);
	mark = prop("military_sandbag_desert_single_bent", ground(pos), 0);	// where it went off
	wait 15;
	mark delete();
}

metres(units)
{
	return int(units / 39.37 * 10 + 0.5) / 10.0;
}

crossed(a, b)
{
	for (i = 0; i < level.windows.size; i++)
	{
		w = level.windows[i];
		n = anglesToForward((0, w.yaw, 0));
		da = vectorDot(a - w.origin, n);
		db = vectorDot(b - w.origin, n);
		if (da * db > 0 || da == db) continue;
		p = a + maps\_utility::vectorScale(b - a, da / (da - db)) - w.origin;
		if (abs(p[2]) < w.halfheight && abs(p[0] * n[1] - p[1] * n[0]) < w.halfwidth)
			return w;
	}
	return undefined;
}

// The house is on the far side of its windows (their yaw points into it).
behind(w, pos)
{
	return vectorDot(pos - w.origin, anglesToForward((0, w.yaw, 0))) > 0;
}

abs(x)
{
	if (x < 0) return 0 - x;
	return x;
}

// Development only (+set vr_tour 1): a few places and directions for the pictures.
tour()
{
	wait 1;
	if (getcvar("vr_tour") == "2") { thread throws(); wait 60; }
	if (getcvar("vr_tour") == "3") pick();
	while (1)
	{
		look((1592, 280, -10), 184, 0);
		look((1592, 280, -10), 4, -8);
		look((1760, 340, -6), 2, -8);
		look((1592, 280, -10), 270, 0);
		look((1592, 280, -10), 95, 0);
		look((1240, 300, -5), 190, 10);
	}
}

look(origin, yaw, pitch)
{
	level.player setOrigin(origin);
	level.player setPlayerAngles((pitch, yaw, 0));
	wait 1.2;
}

// vr_tour 2: the launcher presses the grenade key, this aims at each window and then at the first target.
throws()
{
	for (i = 0; i < level.windows.size; i++)
		aim((1740, level.windows[i].origin[1], 0), level.windows[i].origin);
	aim((1592, 280, -10), level.targets[0].origin + (0, 0, 60));
	level.player setPlayerAngles((85, 184, 0));	// one at the feet
	level waittill("thrown");
	level.player setPlayerAngles((0, 184, 0));
	while (level.player.health == level.player.maxhealth) wait 0.05;
	println("vrtest: hurt by a grenade, health " + level.player.health + ", alive " + isalive(level.player));
}

aim(from, to)
{
	level.player setOrigin(from);
	angles = vectorToAngles(to - (from + (0, 0, 60)));
	level.player setPlayerAngles((angles[0] - 3, angles[1], 0));
	level waittill("thrown");
	wait 0.5;
}

// vr_tour 3: the launcher presses the use key, this looks at a few weapons of the ring.
pick()
{
	center = (1592, 280, -10);
	for (i = 0; i < 12; i += 3)
	{
		yaw = level.yaw + 30 + 300.0 * i / (level.weapons.size - 1);
		look(along(center, yaw, 60), yaw, 25);
		wait 1.5;
		println("vrtest: slots " + level.player getWeaponSlotWeapon("primary") + " / " + level.player getWeaponSlotWeapon("primaryb"));
	}
}
