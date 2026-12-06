#!/bin/sh
# Oasis Core on the Shanling M1 Plus, from the card (D202). Goes on the card as oasis/run.sh, beside
# oasis/oasis-core/ (oasis-ui, fonts/, run-oasis.sh). The L2 launcher image (Sonix's M1PLUS.md) runs oasis/run.sh
# once at a boot, before Sonix or the stock player, and renames it run.done only once it has ended: so it is renamed
# here first, and a run that ends with the player forced off is still one run. The rest runs from /tmp, so that
# the shell reading this script holds nothing open on the card.
O=/mnt/mmc/oasis
mv $O/run.sh $O/run.done
sync
cp $O/oasis-core/run-oasis.sh /tmp/run-oasis.sh && exec sh /tmp/run-oasis.sh
echo "OASIS_RUN run-oasis.sh could not be copied to /tmp"
