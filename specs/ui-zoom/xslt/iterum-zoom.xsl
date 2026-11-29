<?xml version="1.0" encoding="UTF-8"?>
<!--
  iterum-zoom.xsl - the Iterum editor zoom dropdown (specs/ui-zoom/plan.md section 7.5; ruled by the user
  2026-11-29). Identity transform for everything else.

    Header (template "Editor", container origin "0, 0", size "940, 52"):
      1. the mode tab strip (IconSegmentButton, control-tag "Mode") moves from x 130 (790 wide) to x 194 (726 wide):
         72.6 px per tab instead of 79;
      2. a "Zoom" label (128, 6, 56 x 12) above the ZoomMenu dropdown (128, 20, 56 x 24) fill the gap between the
         ITERUM logo (text ends near x 102) and the tabs, styled like Iterum's other dropdowns. No control-tag, no
         session-tag (the steps come from the code; zoom is no parameter).

  Apply (one element only; see specs/ui-zoom/plan.md step P.1):
    npx xslt3 -xsl:specs/ui-zoom/xslt/iterum-zoom.xsl -s:plugins/iterum/resources/editor.uidesc
              -o:F:/tmp/ui-zoom/iterum/editor.uidesc
    node specs/ui-zoom/xslt/splice-block.js <uidesc> <xslt-out> <spliced>
         '<view class="CViewContainer" origin="0, 0" size="940, 52" background-color="header"'
-->
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="xml" indent="no" encoding="UTF-8"/>

  <xsl:template match="@*|node()">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
  </xsl:template>

  <!-- 1 + 2. The logo stays; the zoom label and dropdown follow it; the tab strip narrows. -->
  <xsl:template match="template[@name='Editor']/view[@origin='0, 0' and @size='940, 52' and @class='CViewContainer']
                       /view[@class='CTextLabel' and @title='ITERUM']">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
    <xsl:text>&#10;         </xsl:text>
    <xsl:comment> Editor zoom (specs/ui-zoom): between the logo and the mode tabs </xsl:comment>
    <xsl:text>&#10;         </xsl:text>
    <view class="CTextLabel" origin="128, 6" size="56, 12" title="Zoom" font="label-font" font-color="text-dim"
          text-alignment="center" transparent="true" mouse-enabled="false"/>
    <xsl:text>&#10;         </xsl:text>
    <view custom-view-name="ZoomMenu" class="COptionMenu" origin="128, 20" size="56, 24" font="value-font"
          font-color="text" back-color="slider-track" frame-color="border" frame-width="1" style-round-rect="true"
          round-rect-radius="3" text-inset="6, 0" menu-popup-style="true" mouse-enabled="true"
          tooltip="Editor zoom: 100 to 200 %. Remembered on this computer, not saved with the project."/>
  </xsl:template>

  <xsl:template match="template[@name='Editor']/view[@origin='0, 0' and @size='940, 52' and @class='CViewContainer']
                       /view[@control-tag='Mode']">
    <xsl:copy>
      <xsl:for-each select="@*">
        <xsl:choose>
          <xsl:when test="name() = 'origin'"><xsl:attribute name="origin" select="'194, 6'"/></xsl:when>
          <xsl:when test="name() = 'size'"><xsl:attribute name="size" select="'726, 40'"/></xsl:when>
          <xsl:otherwise><xsl:copy/></xsl:otherwise>
        </xsl:choose>
      </xsl:for-each>
      <xsl:apply-templates select="node()"/>
    </xsl:copy>
  </xsl:template>
</xsl:stylesheet>
