ardour {
	["type"]    = "dsp",
	name        = "Gap Noise",
	category    = "Distortion",
	license     = "MIT",
	author      = "custom",
	description = [[Upward compressor that distorts what it lifts.
The quieter the input gets, the more it is lifted (gently, like a low-ratio
compressor set very low) and the harder the lifted signal is driven into a
distortion stage. Loud notes pass almost clean; as they decay, the tail and
the background noise rise and break up. A new attack pulls everything back
down within the Attack time. Mono.]]
}

function dsp_ioconfig ()
	return { { audio_in = 1, audio_out = 1 } }
end

-- control indices
local P_THR, P_RATIO, P_MAXG, P_ATT, P_HOLD, P_REL,
      P_CURVE, P_DFLOOR, P_DRIVE, P_MODE, P_HPF, P_LPF, P_TONE, P_DLVL, P_MIX, P_OUT, P_CEIL,
      O_IN, O_LIFT, O_DIST = 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20

function dsp_params ()
	return {
		{ ["type"] = "input", name = "Threshold", min = -70, max = 0, default = -12, unit = "dB",
		  doc = "Above this level nothing happens. Below it the signal is lifted, more and more the further it falls." },
		{ ["type"] = "input", name = "Ratio", min = 1, max = 10, default = 3, logarithmic = true,
		  doc = "Upward ratio. 1 = no effect. 2 = for every 2 dB the input falls below threshold, the output only falls 1 dB." },
		{ ["type"] = "input", name = "Max Lift", min = 0, max = 60, default = 36, unit = "dB",
		  doc = "Upper limit for the lift. Distortion reaches its maximum when the lift reaches this value." },
		{ ["type"] = "input", name = "Attack", min = 0.5, max = 200, default = 5, unit = "ms", logarithmic = true,
		  doc = "How fast the lift (and the distortion) drops when a note hits." },
		{ ["type"] = "input", name = "Hold", min = 0, max = 5, default = 0, unit = "s",
		  doc = "Wait after the signal drops below Threshold (or after a new note) before the lift starts to grow." },
		{ ["type"] = "input", name = "Release", min = 50, max = 10000, default = 2000, unit = "ms", logarithmic = true,
		  doc = "How slowly the lift grows as the note fades. This is what makes the noise creep in." },
		{ ["type"] = "input", name = "Distortion Curve", min = 0.3, max = 4, default = 1,
		  doc = "How distortion follows the lift. 1 = proportional. >1 = stays clean longer, then breaks up late. <1 = dirty early." },
		{ ["type"] = "input", name = "Distortion Floor", min = 0, max = 100, default = 0, unit = "%",
		  doc = "Minimum distortion, even on loud notes with no lift. The lift adds distortion on top of this." },
		{ ["type"] = "input", name = "Max Drive", min = 0, max = 40, default = 24, unit = "dB",
		  doc = "How hard the signal is pushed into the distortion at full lift (independent of the input level)." },
		{ ["type"] = "input", name = "Distortion Type", min = 0, max = 4, default = 0, enum = true, scalepoints = {
			["Saturation"] = 0, ["Hard Clip"] = 1, ["Wavefolder"] = 2, ["Asymmetric Fuzz"] = 3, ["Bitcrush"] = 4 } },
		{ ["type"] = "input", name = "Low Cut", min = 20, max = 2000, default = 120, unit = "Hz", logarithmic = true,
		  doc = "High-pass before the distortion. Low = keep the 50/60 Hz hum, high = only hiss and fizz." },
		{ ["type"] = "input", name = "High Cut", min = 500, max = 20000, default = 7000, unit = "Hz", logarithmic = true,
		  doc = "Low-pass after the distortion." },
		{ ["type"] = "input", name = "Tone", min = 0, max = 100, default = 0, unit = "%",
		  doc = "RAT-style filter on the whole output. 0 = bright (open), 100 = dark (about 475 Hz). Turn up to go from treble to bass." },
		{ ["type"] = "input", name = "Distortion Level", min = -24, max = 24, default = 6, unit = "dB",
		  doc = "Level of the distorted signal relative to the clean lifted one." },
		{ ["type"] = "input", name = "Mix", min = 0, max = 100, default = 100, unit = "%",
		  doc = "How much the distorted signal replaces the clean lifted one at full lift." },
		{ ["type"] = "input", name = "Output", min = -24, max = 12, default = 0, unit = "dB" },
		{ ["type"] = "input", name = "Ceiling", min = -24, max = 0, default = -1, unit = "dB",
		  doc = "Final safety clip. Nothing leaves the plugin above this level." },
		{ ["type"] = "output", name = "Input Level", min = -120, max = 0 },
		{ ["type"] = "output", name = "Lift dB", min = 0, max = 60 },
		{ ["type"] = "output", name = "Distortion %", min = 0, max = 100 },
	}
end

local exp, log, floor = math.exp, math.log, math.floor
local TWO_PI = 2 * math.pi
local LN10_20 = log (10) / 20
local DB_PER_LN = 20 / log (10)
local STEP = 16 -- gain computer runs every 16 samples

local sr = 48000
-- state
local env, lift, hold_left = 0, 0, 0      -- detector (linear), lift (dB), hold counter (steps)
local g, d, b, q = 1, 1, 0, 64            -- current gain, drive, blend, bitcrush steps
local gi, di, bi, qi = 0, 0, 0, 0         -- per-sample increments towards next step
local ws, wsi = 1, 0                      -- distortion level (gain) and its increment
local cnt = 0
local rk, crc, crv = 1, 0, 0                -- bitcrush: hold length, counter, held value
local h1, h2, l1, l2, dcx, dcy = 0, 0, 0, 0, 0, 0
local tf = 0                     -- tone filter state

function dsp_init (rate)
	sr = rate
	env, lift, hold_left = 0, 0, 0
	g, d, b, q = 1, 1, 0, 64
	gi, di, bi, qi = 0, 0, 0, 0
	ws, wsi = 1, 0
	cnt = 0
	rk, crc, crv = 1, 0, 0
	h1, h2, l1, l2, dcx, dcy = 0, 0, 0, 0, 0, 0
	tf = 0
end

-- dsp_run works on local copies of the state; this writes them back
local function save_state (...)
	env, lift, hold_left, g, d, b, q, gi, di, bi, qi, ws, wsi, cnt, rk, crc, crv, h1, h2, l1, l2, dcx, dcy, tf = ...
end

local function onepole (hz)
	return 1 - exp (-TWO_PI * hz / sr)
end

function dsp_run (ins, outs, n_samples)
	local ctrl = CtrlPorts:array ()

	if ins[1] ~= outs[1] then
		ARDOUR.DSP.copy_vector (outs[1], ins[1], n_samples)
	end
	local a = outs[1]:array ()

	-- coefficients (once per block)
	local thr    = ctrl[P_THR]
	local slope  = 1 - 1 / ctrl[P_RATIO]
	local maxg   = ctrl[P_MAXG]
	local att_k  = 1 - exp (-STEP / (ctrl[P_ATT] * 0.001 * sr))
	local rel_k  = 1 - exp (-STEP / (ctrl[P_REL] * 0.001 * sr))
	local hold_n = ctrl[P_HOLD] * sr / STEP
	local curve  = ctrl[P_CURVE]
	local dfloor = ctrl[P_DFLOOR] / 100
	local dmax   = ctrl[P_DRIVE] * LN10_20
	local mode   = floor (ctrl[P_MODE] + 0.5)
	local hpa    = onepole (ctrl[P_HPF])
	local lpa    = onepole (ctrl[P_LPF])
	local tone   = ctrl[P_TONE] / 100
	local tna    = onepole (20000 * (475 / 20000) ^ tone) -- log sweep 20 kHz -> 475 Hz
	local tone_on = tone > 0
	local dlvl_ln = ctrl[P_DLVL] * LN10_20
	local mix    = ctrl[P_MIX] / 100
	local outg   = 10 ^ (ctrl[P_OUT] / 20)
	local ceil   = 10 ^ (ctrl[P_CEIL] / 20)
	local det_a  = 1 - exp (-1 / (0.001 * sr))   -- detector attack 1 ms
	local det_r  = 1 - exp (-1 / (0.05 * sr))    -- detector release 50 ms
	local dcr    = 1 - TWO_PI * 10 / sr          -- DC blocker ~10 Hz
	local inv_step = 1 / STEP

	local env, lift, hold_left = env, lift, hold_left
	local g, d, b, q, gi, di, bi, qi, cnt = g, d, b, q, gi, di, bi, qi, cnt
	local ws, wsi = ws, wsi
	local rk, crc, crv = rk, crc, crv
	local h1, h2, l1, l2, dcx, dcy, tf = h1, h2, l1, l2, dcx, dcy, tf
	local dist = 0

	for s = 1, n_samples do
		local x = a[s]

		-- peak detector
		local ax = x < 0 and -x or x
		if ax > env then env = env + (ax - env) * det_a
		else env = env + (ax - env) * det_r end

		-- gain computer (control rate)
		cnt = cnt - 1
		if cnt <= 0 then
			cnt = STEP
			local lvl = log (env + 1e-9) * DB_PER_LN
			local target = (thr - lvl) * slope
			if target <= 0 then
				target = 0
				hold_left = hold_n                -- above threshold: keep the hold armed
			elseif target > maxg then target = maxg end
			if target < lift then             -- louder: pull down (attack)
				if target < lift - 6 then hold_left = hold_n end -- a real new note restarts the hold
				lift = lift + (target - lift) * att_k
			elseif hold_left > 0 then
				hold_left = hold_left - 1
			else                              -- quieter: creep up (release)
				lift = lift + (target - lift) * rel_k
			end
			local dl = maxg > 0 and lift / maxg or 0   -- distortion coming from the lift
			if dl > 0 then dl = dl ^ curve end
			dist = dfloor + (1 - dfloor) * dl     -- never below the floor
			-- Distortion Level only applies to the lift's share; the floor's
			-- distortion comes in at the clean level, so raising it doesn't jump the volume
			local share = dist > 0 and dl / dist or 1
			wsi = (exp (dlvl_ln * share) - ws) * inv_step
			-- next values, reached linearly over the coming STEP samples
			gi = (exp (lift * LN10_20) - g) * inv_step
			di = (exp (dist * dmax) - d) * inv_step
			bi = (dist * mix - b) * inv_step
			qi = ((2 + 62 * (1 - dist) * (1 - dist)) - q) * inv_step
			rk = 1 + floor (dist * dist * 15)   -- sample-rate reduction grows with distortion
		end
		g = g + gi; d = d + di; b = b + bi; q = q + qi; ws = ws + wsi

		-- clean lifted signal
		local y = x * g

		-- distorted branch: low cut, normalise to the detected level, drive, shape.
		-- Normalising makes the amount of distortion depend only on the lift,
		-- not on how quiet the noise floor happens to be.
		local h = x
		h1 = h1 + (h - h1) * hpa; h = h - h1
		h2 = h2 + (h - h2) * hpa; h = h - h2
		local lvl = env + 1e-6
		local v = h * d / lvl
		local w
		if mode == 0 then                          -- saturation (tanh)
			w = 1 - 2 / (exp (2 * v) + 1)
		elseif mode == 1 then                      -- hard clip
			w = v > 1 and 1 or (v < -1 and -1 or v)
		elseif mode == 2 then                      -- triangle wavefolder
			local t = (v + 1) % 4
			if t > 2 then t = 4 - t end
			w = t - 1
		elseif mode == 3 then                      -- asymmetric fuzz
			local t = v * 1.5 + 0.6
			w = (1 - 2 / (exp (2 * t) + 1)) - 0.5370496
		else                                       -- bitcrush: fewer bits and lower rate as distortion grows
			crc = crc - 1
			if crc <= 0 then
				crc = rk
				local t = v * 0.3
				if t > 1 then t = 1 elseif t < -1 then t = -1 end
				crv = floor (t * q + 0.5) / q
			end
			w = crv
		end
		-- DC blocker, high cut
		local dc = w - dcx + dcr * dcy
		dcx, dcy = w, dc
		l1 = l1 + (dc - l1) * lpa
		l2 = l2 + (l1 - l2) * lpa
		w = l2 * lvl * g * ws              -- back to the lifted level

		-- clean while loud, distorted as it gets quiet
		local o = y + (w - y) * b
		-- tone: one-pole low-pass over everything, like the RAT's Filter knob
		tf = tf + (o - tf) * tna
		if tone_on then o = tf end
		o = o * outg
		if o > ceil then o = ceil elseif o < -ceil then o = -ceil end
		a[s] = o
	end

	save_state (env, lift, hold_left, g, d, b, q, gi, di, bi, qi, ws, wsi, cnt, rk, crc, crv, h1, h2, l1, l2, dcx, dcy, tf)

	-- meters
	ctrl[O_IN] = env > 1e-6 and 20 * log (env, 10) or -120
	ctrl[O_LIFT] = lift
	local dd = maxg > 0 and lift / maxg or 0
	if dd > 0 then dd = dd ^ curve end
	ctrl[O_DIST] = (dfloor + (1 - dfloor) * dd) * 100
end

-- Factory presets. Parameters are matched by name, so these survive edits to the script.
function presets ()
	return {
		{ name = "Void Gaps", params = {
			["Threshold"] = -23.907, ["Ratio"] = 4.654, ["Max Lift"] = 32.289,
			["Attack"] = 0.97, ["Hold"] = 0.026, ["Release"] = 77.4,
			["Distortion Curve"] = 0.981, ["Distortion Floor"] = 0, ["Max Drive"] = 36.289, ["Distortion Type"] = 0,
			["Low Cut"] = 80.2, ["High Cut"] = 7000, ["Tone"] = 0, ["Distortion Level"] = 12.68,
			["Mix"] = 98.97, ["Output"] = 0, ["Ceiling"] = -1 } },
		{ name = "impro", params = {
			["Threshold"] = -10.557, ["Ratio"] = 2.664, ["Max Lift"] = 33.835,
			["Attack"] = 0.5, ["Hold"] = 0.077, ["Release"] = 65.8,
			["Distortion Curve"] = 1.006, ["Distortion Floor"] = 38.14, ["Max Drive"] = 32.454, ["Distortion Type"] = 0,
			["Low Cut"] = 56.1, ["High Cut"] = 7000, ["Tone"] = 23.71, ["Distortion Level"] = 17.381,
			["Mix"] = 100, ["Output"] = 3.34, ["Ceiling"] = -1 } },
	}
end
