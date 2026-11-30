<?xml version="1.0" encoding="UTF-8"?>
<!--
  ruinae-zoom.xsl - the Ruinae editor zoom segment button (specs/ui-zoom/plan.md section 7.6; ruled by the user
  2026-11-29). Identity transform for everything else.

    Top bar (template "editor", container origin "0, 0", size "1400, 40"):
      a ZoomSegments button (100/125/150/175/200 %), unlabelled, right of Save at (630, 8), 230 x 25, styled like the
      SOUND/MOD/FX/SEQ tab selector. Nothing else moves. No control-tag, no session-tag, no segment-names (the steps
      come from the code; zoom is no parameter).

  Apply (one element only; see specs/ui-zoom/plan.md step P.1):
    npx xslt3 -xsl:specs/ui-zoom/xslt/ruinae-zoom.xsl -s:plugins/ruinae/resources/editor.uidesc
              -o:F:/tmp/ui-zoom/ruinae/editor.uidesc
    node specs/ui-zoom/xslt/splice-block.js <uidesc> <xslt-out> <spliced>
         '<view class="CViewContainer" origin="0, 0" size="1400, 40" transparent="true">'
-->
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="xml" indent="no" encoding="UTF-8"/>

  <xsl:template match="@*|node()">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
  </xsl:template>

  <xsl:template match="template[@name='editor']/view[@origin='0, 0' and @size='1400, 40' and @class='CViewContainer']
                       /view[@custom-view-name='SavePresetButton']">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
    <xsl:text>&#10;&#10;            </xsl:text>
    <xsl:comment> Editor zoom (specs/ui-zoom): right of Save, styled like the tab selector </xsl:comment>
    <xsl:text>&#10;            </xsl:text>
    <view custom-view-name="ZoomSegments" class="CSegmentButton" origin="630, 8" size="230, 25"
          font="~ NormalFont" text-color="text-secondary" text-color-highlighted="text-light"
          frame-color="frame-dropdown" gradient="Default TextButton Gradient"
          gradient-highlighted="Default TextButton Gradient Highlighted" round-radius="4" transparent="true"
          tooltip="Editor zoom: 100 to 200 %. Remembered on this computer, not saved with the project."/>
  </xsl:template>
</xsl:stylesheet>
