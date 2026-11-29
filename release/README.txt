MPC Calculator {version} for the Akai MPC Sample
================================================

MPC Calculator is a standalone app that runs from a microSD card.
No SSH or network connection is needed on the MPC.


Requirements
------------
- MPC Sample on firmware 1.3.0.12, 1.4.0.7 or 1.4.0.8. The calculator
  checks the stock firmware before it starts.
- On firmware 1.4: Developer Mode on, in the stock app's Settings on the
  DEV ENHANCEMENTS (BETA) page.
- A microSD card for the MPC (the one you already use is fine).


Stock autorun
-------------
1. Back up the card. If it already has a folder named "autorun" at its top
   level (MPC Sample Plugins or Melodee use one, for example), move it
   somewhere safe: this one replaces it.
2. Copy the "autorun" folder and "autorun.sh" from this zip to the top
   level of the card, so the card has autorun.sh, autorun/autorun.sh,
   autorun/autorun.json, autorun/autorun.check and autorun/sample-base/.
   Do not edit or rename anything inside them: the MPC refuses an autorun
   whose files changed.
3. Put the card in the MPC and switch it on. The stock app starts first.
   On firmware 1.4 it asks whether to run the card's autorun script:
   press Yes. The calculator opens. Tap Power, then choose Exit to return to stock.
4. To uninstall, remove the calculator's "autorun" folder and "autorun.sh"
   from the card, then restore any files you moved in step 1.


SampleBoot
----------
1. On a card with SampleBoot installed, copy the ZIP's "autorun" folder
   into "autorun/mods" and rename the copied folder "mpc-calculator".
   Keep SampleBoot's top-level files.
2. Start SampleBoot and choose MPC Calculator. Tap Power, then choose Exit
   to return to the stock app. Power the MPC off and on to open the
   SampleBoot menu again.
3. To uninstall, remove "autorun/mods/mpc-calculator".


MP Selector
-----------
MP Selector 1.1 or later can read this package. The current launcher is
documented as tested on Akai firmware 1.4.0.8.

1. On a card with MP Selector installed, copy only the ZIP's
   "firmware/mpc-calculator" folder into the card's "firmware" folder.
   You can also import the original ZIP from MP Selector's Add Firmware page.
2. Open MPC Calculator from Cover Flow. Tap Power, then choose Exit to
   return to Cover Flow.
3. To uninstall, remove "firmware/mpc-calculator".


Reporting problems
------------------
Include your firmware version, launcher, what happened, and the version
line below. Check the folder placement for your launcher above.

Settings are saved inside the calculator's own card folder. A short Power
press opens the app's menu. Choose Turn off to shut the MPC down after the
calculator releases the hardware. The app waits for system shutdown to
begin before exiting. If shutdown does not begin within five seconds,
the app exits and its launcher takes over. Other Power key handlers on
firmware 1.4 have not been verified on hardware.


Version and source
------------------
MPC Calculator {version}, source commit {commit}
Source code: {source}

MPC Calculator is free software under the GNU Affero General Public License,
version 3 (licenses/LICENSE-AGPL-3.0.txt). It uses JUCE under the AGPLv3;
see licenses/. Not affiliated with or endorsed by inMusic or Akai
Professional.
