-- Classic+: the banner "a spire was raised" (spires.xml: window spire_banner, spire_banner.h). The server starts it (SPIRES:RAISED);
-- this is only the entry point to play it without the server. Nothing here runs per frame.
--   game:spireBanner(index, side)
-- index: the spire as in game:spiresShow (from 1, the order of the Spires window list); side: 1 or "kami", 2 or "karavan";
-- Several calls queue (3 wait at most). The bonus line shows the bonus of that spire.

function game:spireBanner(index, side)
	if type(side) == "string" then
		side = (side == "karavan") and 2 or 1
	end
	spireBanner(tonumber(index) or 1, tonumber(side) or 1)
end
