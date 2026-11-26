<?xml version="1.0" encoding="UTF-8"?>
<!--
  t4-36-body-trim-knob.xsl - the Physics primary row gains the Body Trim knob (fix plan T4.36, MB-284; user ruling
  2026-11-26: a per-pad trim restores the level the strike ceiling of T4.25 took). Identity transform plus:

    1. A control tag "BodyTrim" = 328 (kBodyTrimId, plugin_ids.h), after Kettle.
    2. The Physics primary row (knobs y 286, labels y 328) goes from six knobs on a 60 px pitch to seven on a 54 px
       pitch, x = 12 + 54 i, with Body Trim (an ArcKnob and its "Trim" label) next to Level, which it belongs with:
         Material  16 -> 12      Size    76 -> 66      Decay  136 -> 120     Strike  196 -> 174
         Level    256 -> 228     Trim   (new) 282      Cpl Amt 316 -> 336
       The last knob ends at 376, inside the Physics fieldset (4..392). Sizes and every other attribute stay.
    3. The comment that describes the Physics rows names the new knob count.

  Apply:  npx xslt3 -xsl:specs/membrum-audit/xslt/t4-36-body-trim-knob.xsl
                    -s:plugins/membrum/resources/editor.uidesc -o:OUT
  No strip-space and no indent: whitespace text nodes are copied, so only the rewritten values and the two new
  elements are new. Then restore the file's own formatting on OUT (line ends, the attribute layout of the
  elements the serializer rewrote): the rewritten values and the inserted lines are the only change to keep.
-->
<xsl:stylesheet version="3.0"
                xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
                xmlns:xs="http://www.w3.org/2001/XMLSchema"
                xmlns:map="http://www.w3.org/2005/xpath-functions/map"
                exclude-result-prefixes="xs map">

  <xsl:output method="xml" encoding="UTF-8" indent="no"/>
  <xsl:mode on-no-match="shallow-copy"/>

  <!-- Primary-row origin moves, keyed by the view's old origin. -->
  <xsl:variable name="move" as="map(xs:string, xs:string)"
                select="map {
                  '16, 286'  : '12, 286',
                  '16, 328'  : '12, 328',
                  '76, 286'  : '66, 286',
                  '76, 328'  : '66, 328',
                  '136, 286' : '120, 286',
                  '136, 328' : '120, 328',
                  '196, 286' : '174, 286',
                  '196, 328' : '174, 328',
                  '256, 286' : '228, 286',
                  '256, 328' : '228, 328',
                  '316, 286' : '336, 286',
                  '316, 328' : '336, 328'
                }"/>

  <!-- The views of the primary row, by control tag or label title. -->
  <xsl:variable name="rowViews" as="xs:string*"
                select="('Material', 'Size', 'Decay', 'StrikePosition', 'Level', 'CouplingAmount',
                         'Strike', 'Cpl Amt')"/>

  <!-- 1. control tag -->
  <xsl:template match="control-tags/control-tag[@name = 'Kettle']">
    <xsl:copy-of select="."/>
    <xsl:text>&#10;    </xsl:text>
    <control-tag name="BodyTrim" tag="328"/>
  </xsl:template>

  <!-- 3. the comment that describes the Physics rows -->
  <xsl:template match="comment()[normalize-space(.) = 'Physics: primary 6 knobs + detail 10 controls (Phase 8A/8C/8D/8E, T4.7)']">
    <xsl:comment> Physics: primary 7 knobs + detail 10 controls (Phase 8A/8C/8D/8E, T4.7, T4.36) </xsl:comment>
  </xsl:template>

  <!-- 2a. move the row's views (SelectedPadAdvanced only) -->
  <xsl:template match="template[@name = 'SelectedPadAdvanced']//view[(@control-tag, @title) = $rowViews]
                         [map:contains($move, string(@origin))]">
    <xsl:copy>
      <xsl:for-each select="@*">
        <xsl:choose>
          <xsl:when test="name() = 'origin'">
            <xsl:attribute name="origin" select="map:get($move, string(.))"/>
          </xsl:when>
          <xsl:otherwise><xsl:copy-of select="."/></xsl:otherwise>
        </xsl:choose>
      </xsl:for-each>
    </xsl:copy>
    <!-- 2b. Body Trim after the Level label -->
    <xsl:if test="@title = 'Level' and @origin = '256, 328'">
      <xsl:text>&#10;        </xsl:text>
      <view class="ArcKnob" control-tag="BodyTrim" origin="282, 286" size="40, 40" arc-color="accent" arc-width="2.5"/>
      <xsl:text>&#10;        </xsl:text>
      <view class="CTextLabel" title="Trim" origin="282, 328" size="40, 12" font="label-font" font-color="text-primary" transparent="true" horizontal-alignment="center"/>
    </xsl:if>
  </xsl:template>

</xsl:stylesheet>
